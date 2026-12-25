/* Sticks and disks: SCSI commands over two bulk endpoints ("bulk-only transport").
 * shortcut: one sector in a command; ask for several when large files are too slow. */
#include "usb_internal.h"
#include "klog.h"

#define SECTOR 512
#define DISKS 4
#define TRANSFER_MS 10000           /* a stick may stop to tidy up, a disk to start turning */

typedef struct {
    usb_device_t* dev;              /* 0: this entry is free */
    usb_endpoint_t *in, *out;
    uint32_t number, sectors, tag;
} disk_t;

static disk_t disks[DISKS];
static uint32_t last_number = 1, changes;

static int transport(disk_t* k, const uint8_t* command, int command_len, void* data, uint32_t len, int in) {
    uint8_t cbw[31] = { 'U', 'S', 'B', 'C' }, csw[13];
    uint32_t tag = ++k->tag;
    memcpy(cbw + 4, &tag, 4);
    memcpy(cbw + 8, &len, 4);
    cbw[12] = in ? 0x80 : 0;
    cbw[14] = (uint8_t)command_len;
    memcpy(cbw + 15, command, (size_t)command_len);
    if (usb_bulk(k->dev, k->out, cbw, sizeof cbw, TRANSFER_MS) != sizeof cbw) return -1;

    int moved = 0;
    if (len) {
        usb_endpoint_t* ep = in ? k->in : k->out;
        moved = usb_bulk(k->dev, ep, data, len, TRANSFER_MS);
        if (moved < 0 && (ep->code != CODE_STALL || usb_unhalt(k->dev, ep) != 0)) return -1;     /* a stall: it has less to say */
    }
    int got = usb_bulk(k->dev, k->in, csw, sizeof csw, TRANSFER_MS);
    if (got < 0 && k->in->code == CODE_STALL && usb_unhalt(k->dev, k->in) == 0) got = usb_bulk(k->dev, k->in, csw, sizeof csw, TRANSFER_MS);
    if (got != sizeof csw || memcmp(csw, "USBS", 4) != 0 || memcmp(csw + 4, &tag, 4) != 0 || csw[12] > 1) return -1;
    return csw[12] == 0 && moved == (int)len ? 0 : 1;
}

/* 0, 1: the disk refused, -1: no sense in what it said, and it was reset. */
static int scsi(disk_t* k, const uint8_t* command, int command_len, void* data, uint32_t len, int in) {
    int r = transport(k, command, command_len, data, len, in);
    if (r < 0) {
        usb_control(k->dev, 0x21, 0xFF, 0, k->in->interface, 0, 0);
        usb_unhalt(k->dev, k->in);
        usb_unhalt(k->dev, k->out);
    }
    return r;
}

/* What was wrong: the sense key, and the code after it. */
static int sense(disk_t* k) {
    static const uint8_t command[6] = { 0x03, 0, 0, 0, 18, 0 };
    uint8_t s[18] = { 0 };
    if (scsi(k, command, sizeof command, s, sizeof s, 1) != 0) return -1;
    return (s[2] & 15) << 8 | s[12];
}

static uint32_t big32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static int start_disk(disk_t* k) {
    static const uint8_t inquiry[6] = { 0x12, 0, 0, 0, 36, 0 }, ready[6], capacity[10] = { 0x25 };
    uint8_t about[36], size[8];
    if (scsi(k, inquiry, sizeof inquiry, about, sizeof about, 1) < 0 || (about[0] & 31) != 0) return -1;     /* not a disk */
    int up = 0;
    for (int i = 0; i < 25 && !up; i++) {
        int r = scsi(k, ready, sizeof ready, 0, 0, 0), why = r > 0 ? sense(k) : 0;
        up = r == 0;
        if (up) break;
        if (r < 0 || why < 0 || why == 0x23A) return -1;            /* 23A: a card reader without a card */
        usb_sleep(20);
    }
    if (!up || scsi(k, capacity, sizeof capacity, size, sizeof size, 1) != 0) return -1;
    if (big32(size + 4) != SECTOR) { klog_warn("USB: a disk with sectors that are not 512 bytes"); return -1; }
    k->sectors = big32(size) + 1;
    if (!k->sectors) k->sectors = 0xFFFFFFFF;                       /* over 2 TB: the first 2 */
    return 0;
}

int storage_attach(usb_device_t* d) {
    disk_t* k = 0;
    for (int i = 0; i < DISKS && !k; i++) if (!disks[i].dev) k = &disks[i];
    if (!k) return -1;
    memset(k, 0, sizeof *k);
    for (int i = 1; i < USB_ENDPOINTS; i++) {
        if (d->ep[i].kind != KIND_DISK || d->ep[i].interface != d->ep[1].interface) continue;
        if (d->ep[i].address & 0x80) k->in = &d->ep[i]; else k->out = &d->ep[i];
    }
    if (!k->in || !k->out) return -1;
    k->dev = d;
    if (start_disk(k) != 0) { k->dev = 0; return -1; }
    k->number = ++last_number;                                      /* from here on others can see it */
    changes++;
    return 0;
}

void storage_detach(usb_device_t* d) {
    uint64_t flags = arch_irq_save();
    for (int i = 0; i < DISKS; i++) {
        if (disks[i].dev != d) continue;
        if (disks[i].number) changes++;
        memset(&disks[i], 0, sizeof disks[i]);
    }
    arch_irq_restore(flags);
}

static disk_t* find(uint32_t number) {
    for (int i = 0; number && i < DISKS; i++) if (disks[i].dev && disks[i].number == number) return &disks[i];
    return 0;
}

uint32_t usb_disk_next(uint32_t after) {
    uint32_t next = 0;
    for (int i = 0; i < DISKS; i++)
        if (disks[i].dev && disks[i].number > after && (!next || disks[i].number < next)) next = disks[i].number;
    return next;
}

uint32_t usb_disk_sectors(uint32_t number) {
    const disk_t* k = find(number);
    return k ? k->sectors : 0;
}

uint32_t usb_disk_changes(void) { return changes; }

/* Interrupts are off for a whole command, as in ata.c: two that mix would break both. */
static int transfer(uint32_t number, uint32_t lba, uint8_t* buffer, int in) {
    uint8_t command[10] = { in ? 0x28 : 0x2A, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0, 0, 1 };
    int r = -1;
    uint64_t flags = arch_irq_save();
    entropy_event(ENTROPY_DISK);
    disk_t* k = find(number);
    for (int i = 0; k && lba < k->sectors && r != 0 && i < 3; i++) {
        r = scsi(k, command, sizeof command, buffer, SECTOR, in);
        if (r > 0) sense(k);                    /* it refuses everything until it was asked why */
        else if (r < 0 && xhci_unplugged(k->dev->hc, k->dev->root_port)) break;
    }
    arch_irq_restore(flags);
    return r == 0 ? 0 : -1;
}

/* Out of the disk's own cache. Many sticks have none, and refuse the command. */
int usb_disk_flush(uint32_t number) {
    static const uint8_t command[10] = { 0x35 };
    int r = -1;
    uint64_t flags = arch_irq_save();
    disk_t* k = find(number);
    for (int i = 0; k && r != 0 && i < 3; i++) {
        r = scsi(k, command, sizeof command, 0, 0, 0);
        if (r > 0 && sense(k) >> 8 == 5) r = 0;                     /* an unknown command */
        else if (r < 0 && xhci_unplugged(k->dev->hc, k->dev->root_port)) break;
    }
    arch_irq_restore(flags);
    return r == 0 ? 0 : -1;
}

int usb_disk_read(uint32_t disk, uint32_t lba, uint8_t* buffer) { return transfer(disk, lba, buffer, 1); }
int usb_disk_write(uint32_t disk, uint32_t lba, const uint8_t* buffer) { return transfer(disk, lba, (uint8_t*)(uintptr_t)buffer, 0); }
