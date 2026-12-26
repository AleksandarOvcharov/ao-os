/* Intel VT-d. Every device with a driver has page tables of its own; the others have none, and are stopped.
 * Addresses stay what they are: a device sees its pages where the kernel sees them.
 * shortcut: Intel only, up to version 5 (later ones take commands through a queue); AMD's IOMMU is another driver.
 * shortcut: a device behind an old PCI bridge speaks in the bridge's name and is stopped; add the bridge if one is met. */
#include "iommu.h"
#include "acpi.h"
#include "dmar.h"
#include "klog.h"
#include "pmm.h"
#include "string.h"
#include "timer.h"
#include "vmm.h"

#define R_VERSION   0x00
#define R_CAPS      0x08
#define R_CAPS2     0x10
#define R_COMMAND   0x18
#define R_STATUS    0x1C
#define R_ROOT      0x20
#define R_CONTEXT   0x28
#define R_FAULTS    0x34
#define R_PROTECTED 0x64

#define TRANSLATE   (1u << 31)
#define SET_ROOT    (1u << 30)
#define FLUSH_WRITES (1u << 27)
#define QUEUE       (1u << 26)
#define INTERRUPTS  (1u << 25)
#define KEPT        0x96FFFFFFu             /* of the status, when a command is given: without those that are done once */

#define REGISTERS   0x4000
#define DOMAINS     15                      /* every IOMMU has room for 16, and 0 may be taken */

typedef struct {
    const dmar_unit_t* info;
    volatile uint8_t* regs;
    uint64_t* root;                         /* 0: left alone */
    uint64_t caps;
    uint32_t tlb;                           /* where its registers for that are */
    int levels;
} unit_t;

typedef struct { unit_t* unit; uint64_t* table; uint16_t source; } domain_t;

static dmar_t dmar;
static unit_t units[DMAR_UNITS];
static domain_t domains[DOMAINS];
static int ndomains, active;
static uint32_t stopped;
static uint16_t stopped_source;

static uint32_t rd(const unit_t* u, uint32_t r) { return *(volatile uint32_t*)(u->regs + r); }
static uint64_t rd64(const unit_t* u, uint32_t r) { return *(volatile uint64_t*)(u->regs + r); }
static void wr(const unit_t* u, uint32_t r, uint32_t v) { *(volatile uint32_t*)(u->regs + r) = v; }
static void wr64(const unit_t* u, uint32_t r, uint64_t v) { *(volatile uint64_t*)(u->regs + r) = v; }

static int wait(const unit_t* u, uint32_t r, uint32_t mask, uint32_t want) {
    stopwatch_t t = stopwatch_start();
    while ((rd(u, r) & mask) != want) if (stopwatch_ms(&t) > 200) return -1;
    return 0;
}

/* Some do not look into the processor's cache. */
static void put(uint64_t* entry, uint64_t value) {
    *(volatile uint64_t*)entry = value;
    asm volatile("clflush (%0); mfence" :: "r"(entry) : "memory");
}

static uint64_t* new_table(void) {
    uint64_t* t = (uint64_t*)(uintptr_t)pmm_alloc_page();
    for (int i = 0; t && i < 512; i++) put(&t[i], 0);
    return t;
}

static int switch_on(const unit_t* u, uint32_t what) {
    wr(u, R_COMMAND, (rd(u, R_STATUS) & KEPT) | what);
    return wait(u, R_STATUS, what, what);
}

static int switch_off(const unit_t* u, uint32_t what) {
    if (!(rd(u, R_STATUS) & what)) return 0;
    wr(u, R_COMMAND, rd(u, R_STATUS) & KEPT & ~what);
    return wait(u, R_STATUS, what, 0);
}

/* It forgets all it has read from the tables. */
static int forget(const unit_t* u) {
    if (u->caps & 1u << 4) {
        wr(u, R_COMMAND, (rd(u, R_STATUS) & KEPT) | FLUSH_WRITES);
        if (wait(u, R_STATUS, FLUSH_WRITES, 0) != 0) return -1;
    }
    wr64(u, R_CONTEXT, 1ull << 63 | 1ull << 61);
    if (wait(u, R_CONTEXT + 4, 1u << 31, 0) != 0) return -1;
    wr64(u, u->tlb, 1ull << 63 | 1ull << 60 | 3ull << 48);
    return wait(u, u->tlb + 4, 1u << 31, 0);
}

/* flags: 3, read and write, in page tables; 1, present, in the root. */
static uint64_t* below(uint64_t* entry, uint64_t flags) {
    if (!*entry) {
        uint64_t* t = new_table();
        if (!t) return 0;
        put(entry, (uintptr_t)t | flags);
    }
    return (uint64_t*)(uintptr_t)(*entry & PTE_ADDR_MASK);
}

/* The device's own page tables; 0: no memory, or no room. */
static domain_t* domain_of(unit_t* u, uint16_t source) {
    for (int i = 0; i < ndomains; i++) if (domains[i].source == source) return &domains[i];
    if (ndomains == DOMAINS) return 0;
    uint64_t* context = below(&u->root[(source >> 8) * 2], 1);
    uint64_t* table = context ? new_table() : 0;
    if (!table) return 0;
    uint64_t* entry = &context[(source & 0xFF) * 2];
    put(entry + 1, (uint64_t)(ndomains + 1) << 8 | (uint64_t)(u->levels - 2));
    put(entry, (uintptr_t)table | 1);
    domains[ndomains] = (domain_t){ u, table, source };
    return &domains[ndomains++];
}

static int set_pages(domain_t* d, uint64_t address, uint64_t bytes, int allowed) {
    uint64_t at = address & ~(uint64_t)(PAGE_SIZE - 1), end = address + bytes;
    if (end > 1ull << (12 + 9 * d->unit->levels)) return -1;
    for (; at < end; at += PAGE_SIZE) {
        uint64_t* t = d->table;
        for (int level = d->unit->levels - 1; t && level > 0; level--) t = below(&t[at >> (12 + 9 * level) & 511], 3);
        if (!t) return -1;
        put(&t[at >> 12 & 511], allowed ? at | 3 : 0);
    }
    return 0;
}

static unit_t* unit_of(uint16_t source) {
    const dmar_unit_t* info = dmar_unit_of(&dmar, source);
    unit_t* u = info ? &units[info - dmar.units] : 0;
    return u && u->root ? u : 0;
}

static uint16_t source_of(const pci_device_t* dev) { return (uint16_t)(dev->bus << 8 | dev->slot << 3 | dev->function); }

/* 0 or -1; 0 as well if no IOMMU stands before this device. */
static int change(uint16_t source, uint64_t address, uint64_t bytes, int allowed) {
    unit_t* u = unit_of(source);
    if (!u) return 0;
    domain_t* d = domain_of(u, source);
    int r = d ? set_pages(d, address, bytes, allowed) : -1;
    return forget(u) == 0 ? r : -1;
}

/* The graphics processor's own IOMMU: the firmware has set up the screen, and there is no driver to do it again. */
static int only_screen(const dmar_unit_t* info) {
    for (int i = 0; i < info->scope.count; i++) {
        uint16_t s = info->scope.ranges[i].first;
        if (s != info->scope.ranges[i].last || pci_config_read32((uint8_t)(s >> 8), s >> 3 & 31, s & 7, 0x08) >> 24 != 3) return 0;
    }
    return !info->rest && info->scope.count;
}

static int prepare(unit_t* u) {
    uint32_t version = rd(u, R_VERSION);
    if (version == 0xFFFFFFFF || (version >> 4 & 15) > 5) return -1;
    u->caps = rd64(u, R_CAPS);
    u->levels = u->caps & 1u << 10 ? 4 : u->caps & 1u << 9 ? 3 : 0;
    u->tlb = (uint32_t)(rd64(u, R_CAPS2) >> 8 & 0x3FF) * 16 + 8;
    uint32_t records = (uint32_t)(u->caps >> 24 & 0x3FF) * 16, count = (uint32_t)(u->caps >> 40 & 0xFF) + 1;
    if (!u->levels || u->tlb > REGISTERS - 8 || records + count * 16 > REGISTERS) return -1;
    if (switch_off(u, TRANSLATE) != 0 || switch_off(u, QUEUE) != 0 || switch_off(u, INTERRUPTS) != 0) return -1;
    if (u->caps & 3u << 5) {                /* memory the firmware has closed to all devices */
        wr(u, R_PROTECTED, 0);
        if (wait(u, R_PROTECTED, 1, 0) != 0) return -1;
    }
    if (only_screen(u->info)) return 0;
    uint64_t* root = new_table();
    if (!root) return -1;
    u->root = root;
    return 0;
}

static int start(void) {
    for (int i = 0; i < dmar.nunits; i++) {
        units[i].info = &dmar.units[i];
        units[i].regs = vmm_map_device(dmar.units[i].registers, REGISTERS);
        if (!units[i].regs || prepare(&units[i]) != 0) return -1;
    }
    for (int i = 0; i < dmar.nunits; i++) {
        if (!units[i].root) continue;
        wr64(&units[i], R_ROOT, (uintptr_t)units[i].root);
        if (switch_on(&units[i], SET_ROOT) != 0 || forget(&units[i]) != 0) return -1;
    }
    pci_device_t* devices;
    int n = pci_get_devices(&devices);
    for (int r = 0; r < dmar.nregions; r++)
        for (int i = 0; i < n; i++)
            if (dmar_has(&dmar.regions[r].scope, source_of(&devices[i])) &&
                change(source_of(&devices[i]), dmar.regions[r].from, dmar.regions[r].to - dmar.regions[r].from + 1, 1) != 0) return -1;
    for (int i = 0; i < dmar.nunits; i++) if (units[i].root && switch_on(&units[i], TRANSLATE) != 0) return -1;
    return 0;
}

void iommu_init(void) {
    uint32_t length;
    const uint8_t* table = acpi_find("DMAR", &length);
    if (!table) return;
    if (dmar_parse(table, length, &dmar) != 0 || start() != 0) {
        for (int i = 0; i < DMAR_UNITS; i++) if (units[i].regs) { switch_off(&units[i], TRANSLATE); units[i].root = 0; }
        klog_warn("The IOMMU cannot be used: devices reach all memory");
        return;
    }
    active = 1;
    klog_info("IOMMU: devices reach only the memory they are given");
}

int iommu_active(void) { return active; }

int iommu_allow(const pci_device_t* dev, uint64_t address, uint64_t bytes) { return active ? change(source_of(dev), address, bytes, 1) : 0; }

uint64_t dma_alloc(const pci_device_t* dev, uint64_t pages) {
    uint64_t at = pmm_alloc_pages_low(pages);
    if (!at) return 0;
    memset((void*)(uintptr_t)at, 0, pages * PAGE_SIZE);
    if (iommu_allow(dev, at, pages * PAGE_SIZE) == 0) return at;
    dma_free(dev, at, pages);
    return 0;
}

void dma_free(const pci_device_t* dev, uint64_t address, uint64_t pages) {
    if (active && change(source_of(dev), address, pages * PAGE_SIZE, 0) != 0) return;      /* the device may still have them: nobody else gets them */
    pmm_free_pages(address, pages);
}

void iommu_check(void) {
    for (int i = 0; active && i < dmar.nunits; i++) {
        const unit_t* u = &units[i];
        if (!u->root || !(rd(u, R_FAULTS) & 3)) continue;
        uint32_t at = (uint32_t)(u->caps >> 24 & 0x3FF) * 16, count = (uint32_t)(u->caps >> 40 & 0xFF) + 1;
        for (; count--; at += 16) {
            uint64_t high = rd64(u, at + 8);
            if (!(high >> 63)) continue;
            stopped++;
            stopped_source = (uint16_t)high;
            wr(u, at + 12, 1u << 31);
        }
        wr(u, R_FAULTS, 1);
    }
}

uint32_t iommu_stopped(uint16_t* source) {
    *source = stopped_source;
    return stopped;
}
