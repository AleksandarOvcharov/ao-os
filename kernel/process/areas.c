/* Those who change the areas have p->memory (kmutex.h) and p->space, except for a program that does not run yet.
 *
 * The areas of a program's memory: zeroed variables, stack, heap and mappings. A page of them gets
 * memory when it is touched first, by the program (a page fault) or by the kernel for it
 * (process_touch). What lies between them belongs to nobody, so running over an end is a fault. */
#include "process_internal.h"
#include "crypto.h"
#include "entropy.h"
#include "fs.h"
#include "shared.h"

#define STACK_MAX  0x100000ull          /* 1 MiB */
#define THREAD_STACK_MAX 0x40000ull     /* 256 KiB */
#define AREA_MAX   0x40000000ull        /* 1 GiB */

/* Far above everything of the kernel, each somewhere in a range of 1 TiB: an attacker cannot know where. */
#define HEAP_AT    0x100000000000ull
#define MAPS_AT    0x300000000000ull
#define CODE_AT    0x500000000000ull
#define STACK_AT   0x700000000000ull

static uint64_t page_up(uint64_t v) { return (v + PAGE_SIZE - 1) & ~(uint64_t)(PAGE_SIZE - 1); }

static uint64_t somewhere(uint64_t from) {
    uint64_t r;
    if (random_bytes(&r, sizeof r) != 0) r = arch_cycles() * 0x9E3779B97F4A7C15ull >> 20;     /* no good randomness: better than none */
    return from + (r & 0xFFFFFFF) * PAGE_SIZE;
}

uint64_t process_code_address(void) { return somewhere(CODE_AT); }

void process_areas_init(process_t* p) {
    memset(p->areas, 0, sizeof p->areas);
    uint64_t data = PTE_WRITABLE | (vmm_nx_supported() ? PTE_NX : 0);
    for (int i = AREA_STACK; i < AREAS; i++) p->areas[i].flags = data;
    p->areas[AREA_STACK].start = somewhere(STACK_AT);
    p->areas[AREA_STACK].end = p->areas[AREA_STACK].start + STACK_MAX;
    p->areas[AREA_HEAP].start = p->areas[AREA_HEAP].end = somewhere(HEAP_AT);
}

static area_t* area_of(process_t* p, uint64_t page) {
    for (area_t* a = p->areas; a < p->areas + AREAS; a++) if (page >= a->start && page < page_up(a->end)) return a;
    return 0;
}

/* Whether this much more can be promised now. Others may use it up before it is touched. */
static int room_for(uint64_t bytes) {
    return bytes <= AREA_MAX && page_up(bytes) / PAGE_SIZE + PROCESS_SPARE_PAGES <= pmm_get_free_pages();
}

/* A page of a mapped file. It is read before the program can see it: another thread may look meanwhile, or
 * give the mapping away. Called with p->space, which it gives back while it reads. */
static int fault_file(process_t* p, uint64_t page, const area_t* a, uint64_t* flags) {
    char file[sizeof a->file];
    uint64_t start = a->start;
    strcpy(file, a->file);
    spin_unlock(&p->space, *flags);
    int got = -1;
    uint64_t phys = pmm_get_free_pages() > PROCESS_SPARE_PAGES ? pmm_alloc_page() : 0;
    if (phys) {
        memset((void*)(uintptr_t)phys, 0, PAGE_SIZE);
        asm volatile("sti");            /* the disk may take a while */
        got = fs_read_at(file, (uint32_t)(page - start), (char*)(uintptr_t)phys, PAGE_SIZE);
        arch_irq_restore(*flags);
    }
    *flags = spin_lock(&p->space);
    if (!phys) return FAULT_NO_MEMORY;

    int result = 0;
    a = area_of(p, page);
    if (got < 0 || !a || a->start != start || strcmp(a->file, file) != 0) result = FAULT_FORBIDDEN;
    else if (vmm_user_range_ok(p->cr3, page, 1)) got = -1;      /* another thread was faster */
    else if (vmm_map_page_in(p->cr3, page, phys, a->flags | PTE_USER) != 0) result = FAULT_NO_MEMORY;
    if (result || got < 0) pmm_free_page(phys);
    else p->page_count++;
    return result;
}

int process_fault(uint64_t addr, int there) {
    process_t* p = process_get_current();
    uint64_t page = addr & ~(uint64_t)(PAGE_SIZE - 1);
    if (!p->is_user) return FAULT_FORBIDDEN;
    uint64_t flags = spin_lock(&p->space);
    const area_t* a = area_of(p, page);
    int result;
    if (there) result = FAULT_FORBIDDEN;
    else if (vmm_user_range_ok(p->cr3, page, 1)) result = 0;    /* another thread touched it at the same time */
    else if (!a) result = FAULT_FORBIDDEN;
    else if (a->shared) {
        result = vmm_map_page_in(p->cr3, page, shared_page(a->shared - 1, page - a->start), a->flags | PTE_USER) == 0 ? 0 : FAULT_NO_MEMORY;
        if (result == 0) p->page_count++;
    }
    else if (a->file[0]) result = fault_file(p, page, a, &flags);
    else result = process_map_zeros(p, page, a->flags) == 0 ? 0 : FAULT_NO_MEMORY;
    spin_unlock(&p->space, flags);
    return result;
}

int process_fault_in_kernel(uint64_t addr) {
    process_t* p = process_get_current();
    if (!p || !p->is_user || !p->had_threads || addr < HEAP_AT || addr >= 0x800000000000ull) return -1;
    uint64_t flags = spin_lock(&p->space);
    int result = process_map_zeros(p, addr, p->areas[AREA_STACK].flags);
    spin_unlock(&p->space, flags);
    return result;
}

int process_touch(uint64_t addr, uint64_t size) {
    if (addr + size < addr) return -1;
    uint64_t cr3 = process_get_current()->cr3;
    for (uint64_t page = addr & ~(uint64_t)(PAGE_SIZE - 1); page < addr + size; page += PAGE_SIZE)
        if (!vmm_user_range_ok(cr3, page, 1) && process_fault(page, 0) != 0) return -1;
    return 0;
}

uint64_t process_heap_move(process_t* p, int64_t delta) {
    area_t* heap = &p->areas[AREA_HEAP];
    uint64_t old = heap->end;
    if (delta > (int64_t)AREA_MAX || delta < -(int64_t)AREA_MAX) return AREA_NONE;
    uint64_t end = old + (uint64_t)delta;
    if (end < heap->start || end > heap->start + AREA_MAX || (delta > 0 && !room_for((uint64_t)delta))) return AREA_NONE;
    uint64_t flags = spin_lock(&p->space);
    heap->end = end;                    /* before the pages go: no thread gets them again */
    spin_unlock(&p->space, flags);
    for (uint64_t va = page_up(end); va < page_up(old); va += PAGE_SIZE) process_unmap_user_page(p, va);
    if (delta < 0 && page_up(end) != end) process_zero_user(p, end, page_up(end) - end);     /* it may be asked for again */
    return old;
}

/* A free one of the areas from..to, somewhere where nothing else is: its number, or -1. */
static int area_new(process_t* p, int from, int to, uint64_t size, const char* file, int shared) {
    int n = from;
    while (n < to && p->areas[n].end) n++;
    if (n == to || size == 0 || !room_for(size)) return -1;
    /* Two in the same place are as good as impossible, but not quite. */
    uint64_t start;
    int taken;
    do {
        start = somewhere(MAPS_AT);
        taken = 0;
        for (int i = AREA_MAPS; i < AREAS; i++)
            taken |= p->areas[i].end && start <= page_up(p->areas[i].end) && p->areas[i].start <= start + page_up(size);
    } while (taken);
    uint64_t flags = spin_lock(&p->space);      /* nobody touches it before it has its file */
    strcpy(p->areas[n].file, file);
    p->areas[n].shared = shared;
    p->areas[n].start = start;
    p->areas[n].end = start + size;
    spin_unlock(&p->space, flags);
    return n;
}

static void area_free(process_t* p, area_t* a) {
    uint64_t start = a->start, end = a->end, flags = spin_lock(&p->space);
    a->start = end;                     /* empty: no thread gets a page there again. The place stays taken */
    spin_unlock(&p->space, flags);
    for (uint64_t va = start; va < end; va += PAGE_SIZE) {
        if (a->shared) process_forget_page(p, va);
        else process_unmap_user_page(p, va);
    }
    if (a->shared) shared_drop(a->shared - 1);
    a->end = 0;
}

uint64_t process_map(process_t* p, uint64_t size, const char* file, int shared) {
    int n = area_new(p, AREA_MAPS, AREA_STACKS, size, file, shared);
    return n < 0 ? AREA_NONE : p->areas[n].start;
}

int process_unmap(process_t* p, uint64_t start) {
    for (int i = AREA_MAPS; i < AREA_STACKS; i++) {
        if (!p->areas[i].end || p->areas[i].start != start) continue;
        area_free(p, &p->areas[i]);
        return 0;
    }
    return -1;
}

void process_drop_shared(process_t* p) {
    for (int i = AREA_MAPS; i < AREA_STACKS; i++) if (p->areas[i].end && p->areas[i].shared) area_free(p, &p->areas[i]);
}

int process_stack_new(process_t* p) { return area_new(p, AREA_STACKS, AREAS, THREAD_STACK_MAX, "", 0); }
void process_stack_free(process_t* p, int area) { area_free(p, &p->areas[area]); }
