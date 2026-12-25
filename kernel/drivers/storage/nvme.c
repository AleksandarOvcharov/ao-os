/* An SSD behind an NVMe controller on PCI. Commands go into a queue in memory and answers come back in another.
 * shortcut: one command at a time, without interrupts; give it more of the queue if it is too slow.
 * shortcut: the first drive that works, its first namespace, sectors of 512 bytes, 2 TB; look further when a computer needs it. */
#include "nvme.h"
#include "disk.h"
#include "entropy.h"
#include "iommu.h"
#include "klog.h"
#include "pmm.h"
#include "string.h"
#include "timer.h"
#include "vmm.h"

#define R_CAPS       0x00
#define R_MASK       0x0C                       /* interrupts that stay away */
#define R_CONTROL    0x14
#define R_STATUS     0x1C
#define R_SIZES      0x24                       /* of the first pair of queues, and where they are */
#define R_COMMANDS   0x28
#define R_ANSWERS    0x30
#define R_DOORBELLS  0x1000
#define REGISTERS    0x2000

#define ENABLE       (6u << 16 | 4u << 20 | 1)  /* commands of 2^6 bytes, answers of 2^4 */
#define ENTRIES      2                          /* the least there can be: one is always free */
#define TIMEOUT_MS   10000
#define DATA_PAGES   (DISK_MOST * 512 / PAGE_SIZE)

#define ADMIN        0                          /* queues */
#define DISK         1

#define MAKE_COMMANDS 0x01                      /* on ADMIN */
#define MAKE_ANSWERS  0x05
#define IDENTIFY      0x06
#define WRITE         0x01                      /* on DISK */
#define READ          0x02
#define TO_THE_DISK   (1u << 30)                /* a write ends when it is out of the drive's own cache */

typedef struct { uint32_t what, space, unused[4]; uint64_t data, data2; uint32_t arg[6]; } command_t;
typedef struct { uint32_t result, unused, queue, status; } answer_t;
_Static_assert(sizeof(command_t) == 64 && sizeof(answer_t) == 16, "NVMe entries have the wrong size");

typedef struct { command_t* commands; volatile answer_t* answers; uint32_t at, phase; } queue_t;

static volatile uint8_t* base;
static queue_t queues[2];
static uint8_t* data;                           /* the pages that the drive reads and writes, */
static uint64_t* list;                          /* and where they are, from the second on */
static uint32_t sectors, stride, most;          /* most: sectors in a command */

static uint32_t rd(uint32_t r) { return *(volatile uint32_t*)(base + r); }
static void wr(uint32_t r, uint32_t v) { *(volatile uint32_t*)(base + r) = v; }
static void wr64(uint32_t r, uint64_t v) { wr(r, (uint32_t)v); wr(r + 4, (uint32_t)(v >> 32)); }

static int wait_ready(uint32_t ready, int ms) {
    stopwatch_t t = stopwatch_start();
    while ((rd(R_STATUS) & 1) != ready) if ((ready && rd(R_STATUS) & 2) || stopwatch_ms(&t) > ms) return -1;      /* 2: it has broken down */
    return 0;
}

/* Gives a command and waits for the answer. page: what the drive reads or writes; more: the second page, or the list of them. */
static int run(int queue, uint32_t what, uint32_t space, const volatile void* page, uint64_t more, uint64_t arg, uint32_t arg2) {
    queue_t* q = &queues[queue];
    volatile answer_t* a = &q->answers[q->at];
    q->commands[q->at] = (command_t){ .what = what, .space = space, .data = (uintptr_t)page, .data2 = more, .arg = { (uint32_t)arg, (uint32_t)(arg >> 32), arg2 } };
    q->at = (q->at + 1) % ENTRIES;
    asm volatile("" : : : "memory");
    wr(R_DOORBELLS + 2 * (uint32_t)queue * stride, q->at);
    stopwatch_t t = stopwatch_start();
    while ((a->status >> 16 & 1) != q->phase) {
        if (disk_pause(&t, TIMEOUT_MS) != 0) {  /* it may still write into the page: no more commands */
            wr(R_CONTROL, 0);
            sectors = 0;
            klog_error("The NVMe drive does not answer and is switched off");
            return -1;
        }
    }
    asm volatile("" : : : "memory");
    uint32_t error = a->status >> 17 & 0x7FF;
    if (!q->at) q->phase ^= 1;
    wr(R_DOORBELLS + (2 * (uint32_t)queue + 1) * stride, q->at);
    return error ? -1 : 0;
}

static int start(const pci_device_t* dev) {
    uint32_t caps = rd(R_CAPS), caps2 = rd(R_CAPS + 4);
    int patience = (int)((caps >> 24) + 1) * 500;
    stride = 4u << (caps2 & 15);
    if (caps == 0xFFFFFFFF || !(caps2 >> 5 & 1) || caps2 >> 16 & 15 || R_DOORBELLS + 4 * stride > REGISTERS) return -1;     /* no disk, or no pages of 4 KB */
    wr(R_CONTROL, 0);                           /* the firmware may have used it */
    if (wait_ready(0, patience) != 0) return -1;

    uint64_t memory = dma_alloc(dev, 5 + DATA_PAGES);
    if (!memory) return -1;
    for (int i = 0; i < 2; i++) queues[i] = (queue_t){ (command_t*)(uintptr_t)(memory + 2 * i * PAGE_SIZE), (answer_t*)(uintptr_t)(memory + (2 * i + 1) * PAGE_SIZE), 0, 1 };
    list = (uint64_t*)(uintptr_t)(memory + 4 * PAGE_SIZE);
    data = (uint8_t*)(uintptr_t)(memory + 5 * PAGE_SIZE);
    for (uint32_t i = 1; i < DATA_PAGES; i++) list[i - 1] = (uintptr_t)data + i * PAGE_SIZE;
    wr(R_MASK, 0xFFFFFFFF);
    wr(R_SIZES, (ENTRIES - 1) << 16 | (ENTRIES - 1));
    wr64(R_COMMANDS, (uintptr_t)queues[ADMIN].commands);
    wr64(R_ANSWERS, (uintptr_t)queues[ADMIN].answers);
    wr(R_CONTROL, ENABLE);
    if (wait_ready(1, patience) != 0 || run(ADMIN, IDENTIFY, 0, data, 0, 1, 0) != 0) goto off;
    most = data[77] && data[77] < 5 ? 8u << data[77] : DISK_MOST;      /* 2^n pages; 0: any number */
    if (most > DISK_MOST) most = DISK_MOST;
    if (run(ADMIN, IDENTIFY, 1, data, 0, 0, 0) != 0) goto off;

    uint64_t size;
    uint32_t format;
    memcpy(&size, data, 8);
    memcpy(&format, data + 128 + 4 * ((data[26] & 15) | (data[26] >> 1 & 0x30)), 4);
    if (size && (format & 0xFFFFFF) != 9u << 16) {              /* 2^9 bytes, and nothing beside them */
        klog_warn("The NVMe drive has no sectors of 512 bytes and is not used");
        goto off;
    }
    uint32_t queue = (ENTRIES - 1) << 16 | DISK;
    if (!size || run(ADMIN, MAKE_ANSWERS, 0, queues[DISK].answers, 0, queue | 1ull << 32, 0) != 0 ||
        run(ADMIN, MAKE_COMMANDS, 0, queues[DISK].commands, 0, queue | (uint64_t)(DISK << 16 | 1) << 32, 0) != 0) goto off;
    sectors = size > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)size;
    return 0;
off:
    wr(R_CONTROL, 0);
    if (wait_ready(0, patience) == 0) dma_free(dev, memory, 5 + DATA_PAGES);
    return -1;
}

void nvme_init(void) {
    pci_device_t* devices;
    int n = pci_get_devices(&devices);
    for (int i = 0; i < n && !sectors; i++) {
        const pci_device_t* dev = &devices[i];
        if (dev->class_code != 0x01 || dev->subclass != 0x08 || dev->prog_if != 0x02) continue;
        uint64_t phys = dev->bar[0] & ~0xFull;
        if ((dev->bar[0] & 6) == 4) phys |= (uint64_t)dev->bar[1] << 32;
        base = phys ? vmm_map_device(phys, REGISTERS) : 0;
        if (!base) continue;
        pci_power_on(dev);
        pci_enable_bus_master(dev);
        start(dev);
    }
    if (sectors) klog_info("NVMe drive found");
}

uint32_t nvme_sectors(void) { return sectors; }

/* One at a time, as in ata.c: there is one place for the data. */
int nvme_transfer(uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out) {
    int r = 0;
    entropy_event(ENTROPY_DISK);
    for (uint32_t n; count && r == 0; lba += n, count -= n) {
        n = count < most ? count : most;
        uint64_t more = n > 16 ? (uintptr_t)list : n > 8 ? list[0] : 0;
        if (out) { memcpy(data, out, n * 512); out += n * 512; }
        r = sectors ? run(DISK, out ? WRITE : READ, 1, data, more, lba, (out ? TO_THE_DISK : 0) | (n - 1)) : -1;
        if (r == 0 && in) { memcpy(in, data, n * 512); in += n * 512; }
    }
    return r;
}
