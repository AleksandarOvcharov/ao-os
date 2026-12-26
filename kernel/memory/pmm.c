#include "pmm.h"
#include "memory.h"
#include "klog.h"
#include "spinlock.h"

/* Bitmap-based physical page frame allocator: 1 bit per 4KB page, 1 means used. The bitmap is as long as the
 * memory found needs, and lies in that memory. */

/* A part of the memory */
typedef struct {
    uint64_t from, to;          /* pages, without to */
    uint64_t lowest;            /* no free page below this one */
} zone_t;

/* Some devices reach only the first 4 GiB, so all others get pages above while there are any. */
static zone_t low, high;

static uint64_t* bitmap;
static uint64_t pages;          /* it has bits for so many */
static uint64_t total_pages = 0;
static uint64_t free_pages = 0;
static uint64_t total_memory_bytes = 0;
static spinlock_t lock = SPINLOCK(LOCK_PAGES);         /* for all of this, once pmm_init() is over */

/* Linker symbol */
extern char _kernel_end[];

static inline int is_used(uint64_t page) { return bitmap[page / 64] >> (page % 64) & 1; }
static inline void set_used(uint64_t page) { bitmap[page / 64] |= 1ull << (page % 64); }

static uint64_t page_up(uint64_t at) { return (at + PAGE_SIZE - 1) / PAGE_SIZE; }

uint32_t pmm_get_e820_count(void) {
    /* Bootloader stores count as 16-bit word at E820_MAP_ADDR */
    uint32_t count = *(volatile uint16_t*)E820_MAP_ADDR;
    return count > 128 ? 0 : count;     /* nobody has so many: there is no map */
}

e820_entry_t* pmm_get_e820_entries(void) {
    return (e820_entry_t*)(E820_MAP_ADDR + 4);
}

/* Whole pages of memory, from the page min on. 0 if there are none. */
static int usable(const e820_entry_t* e, uint64_t min, uint64_t* from, uint64_t* to) {
    if (e->type != E820_USABLE || e->base >= PMM_TOP) return 0;
    uint64_t length = e->length < PMM_TOP - e->base ? e->length : PMM_TOP - e->base;
    *from = page_up(e->base) > min ? page_up(e->base) : min;
    *to = (e->base + length) / PAGE_SIZE;
    return *from < *to;
}

void pmm_add(uint64_t from, uint64_t to) {
    for (uint64_t p = from / PAGE_SIZE; p < to / PAGE_SIZE && p < pages; p++) {
        if (!is_used(p)) continue;
        bitmap[p / 64] &= ~(1ull << (p % 64));
        free_pages++;
    }
    low.lowest = low.from;              /* they may have looked where there was none yet */
    high.lowest = high.from;
}

void pmm_use(const e820_entry_t* map, uint32_t count, uint64_t first, uint8_t* memory) {
    uint64_t from, to, start = page_up(first), mapped = PMM_MAPPED / PAGE_SIZE, below_4g = 0x100000000ull / PAGE_SIZE;

    /* Only usable RAM counts toward the total. Reserved/ACPI/MMIO entries can sit far above real RAM
     * (QEMU reports one ending at 1 TB). */
    total_memory_bytes = pages = free_pages = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!usable(&map[i], 0, &from, &to)) continue;
        total_memory_bytes += map[i].length;
        if (to > pages) pages = to;
    }
    total_pages = total_memory_bytes / PAGE_SIZE;

    uint64_t words = (pages + 63) / 64, own = page_up(words * 8), at = 0;
    for (uint32_t i = 0; i < count && !at; i++)
        if (usable(&map[i], start, &from, &to) && from + own <= (to < mapped ? to : mapped)) at = from;
    if (!at) {
        klog_error("No memory for the table of all pages");
        pages = low.to = high.to = 0;
        return;
    }
    bitmap = (uint64_t*)(memory + at * PAGE_SIZE);
    for (uint64_t i = 0; i < words; i++) bitmap[i] = ~0ull;

    for (uint32_t i = 0; i < count; i++)
        if (usable(&map[i], start, &from, &to) && from < mapped) pmm_add(from * PAGE_SIZE, (to < mapped ? to : mapped) * PAGE_SIZE);
    for (uint64_t p = at; p < at + own; p++) set_used(p);
    free_pages -= own;
    low = (zone_t){ start, pages < below_4g ? pages : below_4g, start };
    high = (zone_t){ below_4g, pages, below_4g };
}

void pmm_init(void) {
    static const e820_entry_t assumed = { 0x100000, 31ull * 1024 * 1024, E820_USABLE, 0 };
    uint32_t count = pmm_get_e820_count();
    const e820_entry_t* map = pmm_get_e820_entries();
    if (count == 0) {
        klog_warn("No E820 memory map found, assuming 32 MB RAM");
        map = &assumed;
        count = 1;
    }
    /* Before the end of the heap everything is taken: the BIOS, the bootloader's page tables, the kernel, its heap */
    pmm_use(map, count, (uint64_t)(uintptr_t)_kernel_end + HEAP_SIZE, 0);
    klog_info("PMM initialized");
}

/* count pages in one piece, or 0. */
static uint64_t take(zone_t* z, uint64_t count) {
    uint64_t run = 0, hole = 0;                         /* hole: the first free page */
    for (uint64_t i = z->lowest; i < z->to; i++) {
        if (i % 64 == 0 && bitmap[i / 64] == ~0ull) { run = 0; i += 63; continue; }
        run = is_used(i) ? 0 : run + 1;
        if (run && !hole) hole = i;
        if (run < count) continue;
        uint64_t first = i + 1 - count;
        for (uint64_t p = first; p <= i; p++) set_used(p);
        free_pages -= count;
        z->lowest = first == hole ? i + 1 : hole;
        return first * PAGE_SIZE;
    }
    if (!hole) z->lowest = z->to;
    return 0;
}

/* Physical memory is identity mapped, so the kernel can use it as one buffer. */
uint64_t pmm_alloc_pages(uint64_t count) {
    if (count == 0) return 0;
    uint64_t flags = spin_lock(&lock);                   /* find and take in one step: two processes must not get the same page */
    uint64_t at = take(&high, count);
    if (!at) at = take(&low, count);
    spin_unlock(&lock, flags);
    return at;
}

uint64_t pmm_alloc_pages_low(uint64_t count) {
    if (count == 0) return 0;
    uint64_t flags = spin_lock(&lock);
    uint64_t at = take(&low, count);
    spin_unlock(&lock, flags);
    return at;
}

uint64_t pmm_alloc_page(void) { return pmm_alloc_pages(1); }

void pmm_free_pages(uint64_t addr, uint64_t count) {
    for (uint64_t i = 0; i < count; i++) pmm_free_page(addr + i * PAGE_SIZE);
}

void pmm_free_page(uint64_t addr) {
    uint64_t page = addr / PAGE_SIZE;
    if (page >= pages) return;
    uint64_t flags = spin_lock(&lock);
    if (is_used(page)) {
        zone_t* z = page < high.from ? &low : &high;
        bitmap[page / 64] &= ~(1ull << (page % 64));
        free_pages++;
        if (page < z->lowest) z->lowest = page;
    }
    spin_unlock(&lock, flags);
}

uint64_t pmm_get_total_pages(void) {
    return total_pages;
}

uint64_t pmm_get_free_pages(void) {
    return free_pages;
}

uint64_t pmm_get_total_memory(void) {
    return total_memory_bytes;
}
