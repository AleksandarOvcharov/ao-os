/* The areas of a program's memory: zeroed variables, stack, heap and mappings. A page of them gets
 * memory when it is touched first, by the program (a page fault) or by the kernel for it
 * (process_touch). What lies between them belongs to nobody, so running over an end is a fault. */
#include "process_internal.h"
#include "crypto.h"
#include "entropy.h"
#include "fs.h"

#define STACK_MAX  0x100000ull          /* 1 MiB */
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

/* Whether this much more can be promised now. Others may use it up before it is touched. */
static int room_for(uint64_t bytes) {
    return bytes <= AREA_MAX && page_up(bytes) / PAGE_SIZE + PROCESS_SPARE_PAGES <= pmm_get_free_pages();
}

int process_fault(uint64_t addr) {
    process_t* p = process_get_current();
    uint64_t page = addr & ~(uint64_t)(PAGE_SIZE - 1);
    if (!p->is_user || vmm_user_range_ok(p->cr3, page, 1)) return FAULT_FORBIDDEN;      /* it is there: it was the wrong use */

    const area_t* a = p->areas;
    while (a < p->areas + AREAS && (page < a->start || page >= page_up(a->end))) a++;
    if (a == p->areas + AREAS) return FAULT_FORBIDDEN;
    if (process_map_user_page(p, page, a->flags) != 0) return FAULT_NO_MEMORY;
    if (!a->file[0]) return 0;

    uint64_t flags = arch_irq_save();
    asm volatile("sti");                /* the disk may take a while */
    int got = fs_read_at(a->file, (uint32_t)(page - a->start), (char*)(uintptr_t)vmm_get_physical_in(p->cr3, page), PAGE_SIZE);
    arch_irq_restore(flags);
    if (got >= 0) return 0;
    process_unmap_user_page(p, page);
    return FAULT_FORBIDDEN;
}

int process_touch(uint64_t addr, uint64_t size) {
    if (addr + size < addr) return -1;
    uint64_t cr3 = process_get_current()->cr3;
    for (uint64_t page = addr & ~(uint64_t)(PAGE_SIZE - 1); page < addr + size; page += PAGE_SIZE)
        if (!vmm_user_range_ok(cr3, page, 1) && process_fault(page) != 0) return -1;
    return 0;
}

uint64_t process_heap_move(process_t* p, int64_t delta) {
    area_t* heap = &p->areas[AREA_HEAP];
    uint64_t old = heap->end;
    if (delta > (int64_t)AREA_MAX || delta < -(int64_t)AREA_MAX) return AREA_NONE;
    uint64_t end = old + (uint64_t)delta;
    if (end < heap->start || end > heap->start + AREA_MAX || (delta > 0 && !room_for((uint64_t)delta))) return AREA_NONE;
    for (uint64_t va = page_up(end); va < page_up(old); va += PAGE_SIZE) process_unmap_user_page(p, va);
    if (delta < 0 && page_up(end) != end) process_zero_user(p, end, page_up(end) - end);     /* it may be asked for again */
    heap->end = end;
    return old;
}

uint64_t process_map(process_t* p, uint64_t size, const char* file) {
    area_t* a = &p->areas[AREA_MAPS];
    while (a < p->areas + AREAS && a->end) a++;
    if (a == p->areas + AREAS || size == 0 || !room_for(size)) return AREA_NONE;
    /* Two in the same place are as good as impossible, but not quite. */
    uint64_t start;
    int taken;
    do {
        start = somewhere(MAPS_AT);
        taken = 0;
        for (int i = AREA_MAPS; i < AREAS; i++)
            taken |= p->areas[i].end && start <= page_up(p->areas[i].end) && p->areas[i].start <= start + page_up(size);
    } while (taken);
    strcpy(a->file, file);
    a->start = start;
    a->end = start + size;
    return start;
}

int process_unmap(process_t* p, uint64_t start) {
    for (int i = AREA_MAPS; i < AREAS; i++) {
        area_t* a = &p->areas[i];
        if (!a->end || a->start != start) continue;
        for (uint64_t va = start; va < a->end; va += PAGE_SIZE) process_unmap_user_page(p, va);
        a->start = a->end = 0;
        return 0;
    }
    return -1;
}
