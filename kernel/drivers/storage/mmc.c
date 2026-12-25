/* eMMC behind an SD host controller (SDHCI) on PCI.
 * shortcut: over one data line at 25 MHz; use eight lines if it is too slow. */
#include "mmc.h"
#include "disk.h"
#include "entropy.h"
#include "iommu.h"
#include "klog.h"
#include "pmm.h"
#include "string.h"
#include "timer.h"
#include "vmm.h"

#define MAP_AT       0xFFFF800001000000ull      /* above what xhci.c takes */

#define R_ADDRESS    0x00                       /* of the data in memory */
#define R_BLOCK      0x04                       /* size, and the number of them above */
#define R_ARGUMENT   0x08
#define R_COMMAND    0x0C                       /* transfer mode, and the command above */
#define R_RESPONSE   0x10
#define R_DATA       0x20
#define R_STATE      0x24
#define R_CONTROL    0x28                       /* bytes: lines and speed, power, -, - */
#define R_CLOCK      0x2C                       /* word: clock; bytes: timeout, reset */
#define R_STATUS     0x30
#define R_STATUS_ON  0x34
#define R_SIGNAL_ON  0x38
#define R_CAPS       0x40
#define R_VERSION    0xFC

#define STATE_BUSY   3u                         /* no command, no data now */
#define ST_COMMAND   0x01u
#define ST_TRANSFER  0x02u
#define ST_WRITE     0x10u
#define ST_READ      0x20u
#define ST_ERROR     0xFFFF8000u
#define RESET_ALL    (1u << 24)
#define RESET_LINES  (6u << 24)

/* What comes back: length, whether its checksum and number are to be checked */
#define NONE 0x00
#define R1   0x1A
#define R1B  0x1B
#define R2   0x09
#define R3   0x02
#define DATA 0x20

#define MANY 0x26                               /* transfer mode: several, so many as were asked for, and then stop the card */

#define DATA_PAGES (DISK_MOST * 512 / PAGE_SIZE)
#define CARD_ERRORS  0xFDF90008u                /* in an R1 answer */

static volatile uint8_t* base;
static uint32_t sectors;
static uint8_t* data;                           /* where the controller puts and finds the data by itself; 0: it cannot */
static int by_sector;                           /* or by byte, up to 2 GB */

static uint32_t rd(uint32_t r) { return *(volatile uint32_t*)(base + r); }
static void wr(uint32_t r, uint32_t v) { *(volatile uint32_t*)(base + r) = v; }

static int wait(uint32_t r, uint32_t mask, uint32_t value, int ms) {
    stopwatch_t t = stopwatch_start();
    do { if ((rd(r) & mask) == value) return 0; } while (stopwatch_ms(&t) <= ms);
    return -1;
}

/* Until one of these comes up, or an error. */
static int wait_status(uint32_t bits, int ms) {
    stopwatch_t t = stopwatch_start();
    do {
        uint32_t s = rd(R_STATUS);
        if (s & ST_ERROR) return -1;
        if (s & bits) { wr(R_STATUS, bits); return 0; }
    } while (disk_pause(&t, ms) == 0);
    return -1;
}

static int command(int number, uint32_t argument, uint32_t kind, uint32_t mode) {
    if (wait(R_STATE, STATE_BUSY, 0, 1000) != 0) return -1;
    wr(R_STATUS, 0xFFFFFFFF);
    wr(R_ARGUMENT, argument);
    wr(R_COMMAND, (uint32_t)number << 24 | kind << 16 | mode);
    if (wait_status(ST_COMMAND, 1000) == 0 && (kind != R1B || wait_status(ST_TRANSFER, 1000) == 0)) return 0;
    wr(R_CLOCK, (rd(R_CLOCK) & 0x00FFFFFF) | RESET_LINES);
    wait(R_CLOCK, RESET_LINES, 0, 100);
    return -1;
}

/* So many sectors in or out. */
static int transfer(int number, uint32_t argument, uint32_t count, uint8_t* in, const uint8_t* out) {
    if (data) { wr(R_ADDRESS, (uint32_t)(uintptr_t)data); if (out) memcpy(data, out, count * 512); }
    wr(R_BLOCK, count << 16 | 7u << 12 | 512);  /* 7: it stops only where 512 KB begin */
    if (command(number, argument, R1 | DATA, (in ? 0x10 : 0) | (count > 1 ? MANY : 0) | (data != 0)) != 0) return -1;
    int bad = (rd(R_RESPONSE) & CARD_ERRORS) != 0;
    for (uint32_t i = 0; !data && i < count * 512 && !bad; i += 4) {
        uint32_t word;
        if (i % 512 == 0 && (bad = wait_status(in ? ST_READ : ST_WRITE, 1000) != 0)) break;
        if (in) { word = rd(R_DATA); memcpy(in + i, &word, 4); }
        else    { memcpy(&word, out + i, 4); wr(R_DATA, word); }
    }
    if (!bad && wait_status(ST_TRANSFER, 5000) == 0) {
        if (data && in) memcpy(in, data, count * 512);
        return 0;
    }
    wr(R_CLOCK, (rd(R_CLOCK) & 0x00FFFFFF) | RESET_LINES);
    wait(R_CLOCK, RESET_LINES, 0, 100);
    if (count > 1) command(12, 0, R1B, 0);      /* it may still be waiting for the rest */
    return -1;
}

static int set_clock(uint32_t khz) {
    int old = (rd(R_VERSION) >> 16 & 0xFF) < 2;                             /* before version 3 of the standard */
    uint32_t from = (rd(R_CAPS) >> 8 & (old ? 0x3F : 0xFF)) * 1000, half = 0;
    if (!from) return -1;
    while (half < (old ? 128 : 1023) && (half ? from / (2 * half) : from) > khz)
        half = old && half ? half * 2 : half + 1;                           /* those can only divide by powers of 2 */
    uint32_t keep = 0x000E0000;                                             /* the longest timeout */
    wr(R_CLOCK, keep);
    wr(R_CLOCK, keep | (half & 0xFF) << 8 | (half >> 8) << 6 | 1);
    if (wait(R_CLOCK, 2, 2, 200) != 0) return -1;
    wr(R_CLOCK, rd(R_CLOCK) | 4);
    return 0;
}

/* Memory for one command that it can reach and that does not lie across 512 KB. */
static void find_memory(const pci_device_t* dev) {
    if (!(rd(R_CAPS) & 1u << 22)) return;
    uint64_t all = dma_alloc(dev, DATA_PAGES * 2), size = DATA_PAGES * PAGE_SIZE, here = (all + size - 1) & ~(size - 1);
    if (all && here + size <= 0x100000000ull) data = (uint8_t*)(uintptr_t)here;
    else if (all) dma_free(dev, all, DATA_PAGES * 2);
}

static int start(const pci_device_t* dev) {
    data = 0;
    if (rd(R_CAPS) == 0xFFFFFFFF) return -1;
    wr(R_CLOCK, RESET_ALL);
    if (wait(R_CLOCK, RESET_ALL, 0, 200) != 0) return -1;
    uint32_t caps = rd(R_CAPS), volts = caps & 1u << 24 ? 7 : caps & 1u << 25 ? 6 : 5;       /* 3.3, 3.0, 1.8 */
    wr(R_CONTROL, volts << 9);
    wr(R_CONTROL, volts << 9 | 1u << 8);
    wr(R_STATUS_ON, 0xFFFFFFFF);
    wr(R_SIGNAL_ON, 0);
    if (set_clock(400) != 0) return -1;
    timer_wait(2);

    command(0, 0, NONE, 0);
    timer_wait(1);
    uint32_t about = 0;
    for (int i = 0; i < 100 && !(about & 1u << 31); i++) {                  /* an SD card does not answer this */
        if (command(1, 0x40FF8080, R3, 0) != 0) return -1;
        about = rd(R_RESPONSE);
        if (!(about & 1u << 31)) timer_wait(1);
    }
    if (!(about & 1u << 31)) return -1;
    by_sector = (about >> 30 & 1);
    if (command(2, 0, R2, 0) != 0 || command(3, 1u << 16, R1, 0) != 0 || command(7, 1u << 16, R1B, 0) != 0) return -1;
    if (set_clock(25000) != 0) return -1;

    find_memory(dev);
    static uint8_t extended[512];
    if (command(16, 512, R1, 0) != 0) return -1;
    if (transfer(8, 0, 1, extended, 0) != 0) {
        data = 0;                               /* some controllers only say that they can */
        if (transfer(8, 0, 1, extended, 0) != 0) return -1;
    }
    memcpy(&sectors, extended + 212, 4);
    return sectors ? 0 : -1;
}

void mmc_init(void) {
    pci_device_t* devices;
    int n = pci_get_devices(&devices);
    for (int i = 0; i < n && !sectors; i++) {
        const pci_device_t* dev = &devices[i];
        if (dev->class_code != 0x08 || dev->subclass != 0x05) continue;
        uint64_t phys = dev->bar[0] & ~0xFull;
        if ((dev->bar[0] & 6) == 4) phys |= (uint64_t)dev->bar[1] << 32;
        if (!phys || vmm_map_page_in(vmm_get_kernel_cr3(), MAP_AT, phys & ~0xFFFull, PTE_WRITABLE | PTE_NOCACHE | PTE_WRITETHROUGH) != 0) continue;
        base = (volatile uint8_t*)(uintptr_t)(MAP_AT + (phys & 0xFFF));
        pci_power_on(dev);
        pci_enable_bus_master(dev);
        if (start(dev) != 0) sectors = 0;
    }
    if (sectors) klog_info("eMMC storage found");
}

uint32_t mmc_sectors(void) { return sectors; }

/* One at a time, as in ata.c. */
int mmc_transfer(uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out) {
    int number = (in ? 17 : 24) + (count > 1);
    entropy_event(ENTROPY_DISK);
    int r = -1;
    for (int i = 0; i < 3 && r != 0; i++) {
        r = transfer(number, by_sector ? lba : lba * 512, count, in, out);
        stopwatch_t t = stopwatch_start();
        while (r == 0 && out) {                                             /* written once it is ready and back in its transfer state */
            if (command(13, 1u << 16, R1, 0) != 0 || rd(R_RESPONSE) & CARD_ERRORS) r = -1;
            else if ((rd(R_RESPONSE) & 0x1F00) == 0x900) break;
            else if (disk_pause(&t, 5000) != 0) r = -1;
        }
    }
    return r;
}
