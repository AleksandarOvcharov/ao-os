/* SATA disks behind an AHCI controller on PCI. Each port of it has a list of commands in memory and works alone.
 * shortcut: one command at a time, and a write is followed by a flush; queue them (NCQ) if a disk is too slow.
 * shortcut: disks only, no CD drives (ATAPI) and no port multipliers; sectors of 512 bytes, 2 TB.
 * shortcut: a disk has to be there from the start; look at a port again when it says that something was plugged in. */
#include "ahci.h"
#include "disk.h"
#include "entropy.h"
#include "iommu.h"
#include "klog.h"
#include "pmm.h"
#include "spinlock.h"
#include "string.h"

/* The controller */
#define R_CAPS      0x00
#define R_CONTROL   0x04
#define R_RANG      0x08                        /* one bit for each port */
#define R_PORTS     0x0C                        /* those that there are */
#define R_CAPS2     0x24
#define R_OWNER     0x28
#define REGISTERS   0x1100
#define CONTROLLERS 4

#define AHCI_ON     (1u << 31)                  /* R_CONTROL */
#define INTERRUPTS  (1u << 1)
#define CAPS_64     (1u << 31)                  /* it reaches all memory */

/* A port, from 0x100 on, 0x80 for each */
#define P_LIST      0x00
#define P_RECEIVED  0x08
#define P_EVENTS    0x10
#define P_WANTED    0x14                        /* events that interrupt */
#define P_COMMAND   0x18
#define P_STATUS    0x20                        /* the disk's own */
#define P_KIND      0x24
#define P_LINK      0x28
#define P_LINK_DO   0x2C
#define P_ERRORS    0x30
#define P_GIVEN     0x38

#define START       (1u << 0)                   /* P_COMMAND */
#define POWER       (1u << 1 | 1u << 2)
#define RECEIVE     (1u << 4)
#define RECEIVING   (1u << 14)
#define STARTED     (1u << 15)
#define AWAKE       (1u << 28)

#define DONE        (1u << 0)                   /* P_EVENTS: the disk has answered */
#define BROKEN      (0xFu << 27)                /* and errors, after which the port stands still */
#define BUSY        0x88u                       /* P_STATUS: working, or it wants data */
#define FAILED      0x21u
#define DISK_KIND   0x00000101u

#define START_MS    10000                       /* it may have to start turning */
#define ANSWER_MS   30000                       /* and tries a bad place for long */

#define IDENTIFY    0xEC                        /* commands; the first of a pair is for disks of up to 128 GB */
static const uint8_t READ[2] = { 0xC8, 0x25 }, WRITE[2] = { 0xCA, 0x35 }, FLUSH[2] = { 0xE7, 0xEA };

/* What the port reads and writes: a page, then DATA_PAGES of the data itself */
typedef struct {
    struct { uint32_t what, moved; uint64_t command; uint32_t unused[4]; } list[32];
    uint8_t received[256];                      /* what the disk sends besides the data */
    uint8_t command[128];
    struct { uint64_t data; uint32_t unused, bytes; } piece;
} shared_t;
_Static_assert(sizeof(shared_t) == 0x590, "AHCI structures have the wrong size");
#define DATA_PAGES  (DISK_MOST * 512 / PAGE_SIZE)

typedef struct {
    volatile uint8_t *base, *port;              /* its controller, and its own part of that */
    int number;
    volatile shared_t* shared;
    uint8_t* data;
    uint32_t sectors;                           /* 0: it is not used, or not any more */
    int large;                                  /* knows sector numbers of 48 bits */
    int interrupts;
    volatile int rang;
} disk_t;

static disk_t disks[AHCI_DISKS];
static int ndisks;
static volatile uint8_t* controllers[CONTROLLERS];
static int ncontrollers;
static spinlock_t giving = SPINLOCK(LOCK_DEVICE);      /* a command is given in several steps, and an answer to the last one may come late */

static uint32_t rd(volatile uint8_t* base, uint32_t r) { return *(volatile uint32_t*)(base + r); }
static void wr(volatile uint8_t* base, uint32_t r, uint32_t v) { *(volatile uint32_t*)(base + r) = v; }
static void wr64(volatile uint8_t* base, uint32_t r, uint64_t v) { wr(base, r, (uint32_t)v); wr(base, r + 4, (uint32_t)(v >> 32)); }

static int wait(volatile uint8_t* base, uint32_t r, uint32_t mask, uint32_t want, int ms) {
    stopwatch_t t = stopwatch_start();
    while ((rd(base, r) & mask) != want) if (disk_pause(&t, ms, 0) != 0) return -1;
    return 0;
}

/* After this the controller leaves the port's memory alone. */
static int stop(volatile uint8_t* port) {
    wr(port, P_WANTED, 0);
    wr(port, P_COMMAND, rd(port, P_COMMAND) & ~START);
    if (wait(port, P_COMMAND, STARTED, 0, 500) != 0) return -1;
    wr(port, P_COMMAND, rd(port, P_COMMAND) & ~RECEIVE);
    return wait(port, P_COMMAND, RECEIVING, 0, 500);
}

static int start_port(disk_t* d) {
    wr64(d->port, P_LIST, (uintptr_t)d->shared->list);
    wr64(d->port, P_RECEIVED, (uintptr_t)d->shared->received);
    wr(d->port, P_ERRORS, 0xFFFFFFFF);
    wr(d->port, P_EVENTS, 0xFFFFFFFF);
    wr(d->port, P_COMMAND, rd(d->port, P_COMMAND) | RECEIVE);
    if (wait(d->port, P_STATUS, BUSY, 0, START_MS) != 0) return -1;
    wr(d->port, P_COMMAND, rd(d->port, P_COMMAND) | START);
    return 0;
}

/* The link is made anew: the disk forgets what it was doing. */
static int reset(disk_t* d) {
    if (stop(d->port) != 0) return -1;
    uint32_t keep = rd(d->port, P_LINK_DO) & ~15u;
    wr(d->port, P_LINK_DO, keep | 1);
    timer_wait(2);
    wr(d->port, P_LINK_DO, keep);
    return wait(d->port, P_LINK, 15, 3, 1000) == 0 ? start_port(d) : -1;
}

static void give_up(disk_t* d) {
    stop(d->port);
    d->sectors = 0;
    klog_error("A SATA disk does not answer and is switched off");
}

/* Gives a command and waits for the answer. 0, 1: the disk refused and is ready again, -1: it is lost. */
static int run(disk_t* d, uint8_t command, uint64_t lba, uint32_t count, int writes, int ms) {
    volatile shared_t* s = d->shared;
    uint32_t bytes = command == IDENTIFY ? 512 : count * 512;
    uint8_t fis[20] = { 0x27, 0x80, command, 0, (uint8_t)lba, (uint8_t)(lba >> 8), (uint8_t)(lba >> 16), 0x40,
                        (uint8_t)(lba >> 24), (uint8_t)(lba >> 32), (uint8_t)(lba >> 40), 0, (uint8_t)count, (uint8_t)(count >> 8) };
    if (!d->large) { fis[7] |= fis[8] & 15; fis[8] = 0; }
    for (unsigned i = 0; i < sizeof fis; i++) s->command[i] = fis[i];
    s->piece.data = (uintptr_t)d->data;
    s->piece.bytes = bytes - 1;
    s->list[0].what = sizeof fis / 4 | (writes ? 1u << 6 : 0) | (bytes ? 1u << 16 : 0);
    s->list[0].moved = 0;
    s->list[0].command = (uintptr_t)s->command;
    uint64_t flags = spin_lock(&giving);
    wr(d->port, P_EVENTS, 0xFFFFFFFF);
    d->rang = 0;
    if (d->interrupts) wr(d->port, P_WANTED, DONE | BROKEN);
    wr(d->port, P_GIVEN, 1);
    spin_unlock(&giving, flags);
    stopwatch_t t = stopwatch_start();
    int broken = 0;
    while (rd(d->port, P_GIVEN) & 1 && !(broken = (rd(d->port, P_EVENTS) & BROKEN) != 0))
        if (disk_pause(&t, ms, d->interrupts ? &d->rang : 0) != 0) return -1;
    asm volatile("" : : : "memory");
    if (!broken && !(rd(d->port, P_STATUS) & (BUSY | FAILED)) && (writes || s->list[0].moved == bytes)) return 0;
    return reset(d) == 0 ? 1 : -1;
}

/* It only holds the port back until the next command: what happened is for run(), perhaps on another processor, which
 * may have seen it already and given that command. */
static void answered(void) {
    for (int c = 0; c < ncontrollers; c++) {
        uint32_t ports = rd(controllers[c], R_RANG);
        for (int i = 0; i < ndisks; i++) {
            if (disks[i].base != controllers[c] || !(ports >> disks[i].number & 1)) continue;
            uint64_t flags = spin_lock(&giving);
            int now = rd(disks[i].port, P_EVENTS) & (DONE | BROKEN);
            if (now) wr(disks[i].port, P_WANTED, 0);
            wr(controllers[c], R_RANG, 1u << disks[i].number);      /* after the port: else it rings on, and the next answer is no news */
            spin_unlock(&giving, flags);
            if (now) disk_rang(&disks[i].rang);
        }
    }
}

static int start_disk(disk_t* d, const pci_device_t* dev, int all_memory) {
    if (stop(d->port) != 0) return -1;
    uint64_t memory = dma_alloc(dev, 1 + DATA_PAGES);
    if (!memory) return -1;
    d->shared = (volatile shared_t*)(uintptr_t)memory;
    d->data = (uint8_t*)(uintptr_t)(memory + PAGE_SIZE);
    if (!all_memory && memory + (1 + DATA_PAGES) * PAGE_SIZE > 0x100000000ull) goto off;
    if (start_port(d) != 0 && reset(d) != 0) { klog_warn("A SATA disk does not get ready and is not used"); goto off; }
    if (rd(d->port, P_KIND) != DISK_KIND) { klog_info("A SATA drive that is no disk is not used"); goto off; }
    int r = run(d, IDENTIFY, 0, 0, 0, START_MS);
    if (r > 0) r = run(d, IDENTIFY, 0, 0, 0, START_MS);
    if (r != 0) { klog_warn("A SATA disk does not say what it is and is not used"); goto off; }
    uint16_t about[256];
    uint64_t size = 0;
    memcpy(about, d->data, 512);
    if ((about[106] & 0xD000) == 0x5000) { klog_warn("A SATA disk has no sectors of 512 bytes and is not used"); goto off; }
    d->large = about[83] >> 10 & 1;
    memcpy(&size, &about[d->large ? 100 : 60], d->large ? 8 : 4);
    d->sectors = size > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)size;
    if (d->sectors) return 0;
off:
    if (stop(d->port) == 0) dma_free(dev, memory, 1 + DATA_PAGES);
    return -1;
}

static int start(const pci_device_t* dev) {
    volatile uint8_t* base = ncontrollers < CONTROLLERS ? pci_memory(dev, 5, 0, REGISTERS) : 0;
    if (!base || rd(base, R_CAPS) == 0xFFFFFFFF) return -1;
    if (rd(base, R_CAPS2) & 1) {                /* the BIOS may still have it */
        wr(base, R_OWNER, rd(base, R_OWNER) | 2);
        wait(base, R_OWNER, 1, 0, 2000);
    }
    wr(base, R_CONTROL, (rd(base, R_CONTROL) | AHCI_ON) & ~INTERRUPTS);
    uint32_t ports = rd(base, R_PORTS);
    for (int n = 0; n < 32; n++) if (ports >> n & 1) {
        volatile uint8_t* port = base + 0x100 + n * 0x80;
        wr(port, P_WANTED, 0);
        wr(port, P_COMMAND, (rd(port, P_COMMAND) & ~(15u << 28)) | POWER | AWAKE);
    }
    timer_wait(5);                              /* a link takes some 10 ms */
    int before = ndisks, interrupts = pci_interrupt(dev, answered) == 0;
    controllers[ncontrollers++] = base;
    for (int n = 0; n < 32 && ndisks < AHCI_DISKS; n++) {
        volatile uint8_t* port = base + 0x100 + n * 0x80;
        if (!(ports >> n & 1) || (rd(port, P_LINK) & 15) != 3) continue;
        disks[ndisks] = (disk_t){ .base = base, .port = port, .number = n, .large = 1 };
        if (start_disk(&disks[ndisks], dev, (rd(base, R_CAPS) & CAPS_64) != 0) != 0) continue;
        disks[ndisks++].interrupts = interrupts;
    }
    if (ndisks == before) { ncontrollers--; return -1; }
    wr(base, R_RANG, 0xFFFFFFFF);
    if (interrupts) wr(base, R_CONTROL, rd(base, R_CONTROL) | INTERRUPTS);
    return 0;
}

void ahci_init(void) {
    static const pci_driver_t driver = { "ahci", 0x010601, 0xFFFFFF, start };
    if (pci_start(&driver)) klog_info("SATA disk found");
}

uint32_t ahci_sectors(uint32_t disk) { return disk < (uint32_t)ndisks ? disks[disk].sectors : 0; }

/* One at a time, as in ata.c. */
int ahci_transfer(uint32_t disk, uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out) {
    disk_t* d = &disks[disk];
    int r = 1;
    entropy_event(ENTROPY_DISK);
    for (int i = 0; i < 3 && r > 0 && ahci_sectors(disk); i++) {
        if (out) memcpy(d->data, out, count * 512);
        r = run(d, (out ? WRITE : READ)[d->large], lba, count, out != 0, ANSWER_MS);
        if (r == 0 && out) r = run(d, FLUSH[d->large], 0, 0, 0, ANSWER_MS);     /* out of its cache, onto the disk */
        if (r < 0) give_up(d);
    }
    if (r == 0 && in) memcpy(in, d->data, count * 512);
    return r == 0 ? 0 : -1;
}
