#include "ata.h"
#include "io.h"
#include "klog.h"
#include "entropy.h"
#include "timer.h"
#include "disk.h"
#include "pci.h"

static int ata_available = 0;
static uint32_t ata_sector_count = 0;
static uint8_t ata_together[2] = { 1, 1 };  /* sectors that each drive has ready after one wait */
static uint8_t ata_drive_select = 0xE0; /* 0xE0=master, 0xF0=slave */

static int interrupts;                      /* they are on */
static volatile int rang;

#define ATA_TIMEOUT_MS 10000    /* a disk may have to start turning, or empty its own cache */
#define ATA_POLLS 1000000

/* 400 ns: only then the status is that of the drive just chosen, or of the command just given. */
static void ata_settle(void) { for (int i = 0; i < 4; i++) inb(ATA_REG_STATUS); }

/* Until the drive is done. */
static int ata_wait_bsy(void) {
    ata_settle();
    stopwatch_t t = stopwatch_start();
    while (inb(ATA_REG_STATUS) & ATA_STATUS_BSY) if (disk_pause(&t, ATA_TIMEOUT_MS, interrupts ? &rang : 0) != 0) return -1;
    return 0;
}

/* After ata_wait_bsy(): a drive that is there has its data ready now. */
static int ata_wait_drq(void) {
    for (int i = 0; i < ATA_POLLS; i++) {
        if (inb(ATA_REG_STATUS) & ATA_STATUS_DRQ) return 0;
    }
    return -1;
}

/* The drive is asked for up to 16 sectors at once. If it cannot, it goes on with one. */
static void ata_find_together(int slave) {
    uint16_t about[256];
    outb(ATA_REG_DRIVE, slave ? 0xB0 : 0xA0);
    ata_settle();
    outb(ATA_REG_COMMAND, ATA_CMD_IDENTIFY);
    ata_settle();
    uint8_t status = inb(ATA_REG_STATUS);
    if (!status || status == 0xFF || ata_wait_bsy() != 0 || (inb(ATA_REG_STATUS) & (ATA_STATUS_ERR | ATA_STATUS_DRQ)) != ATA_STATUS_DRQ) return;
    insw(ATA_REG_DATA, about, 256);
    uint8_t n = (uint8_t)about[47];
    if (n > 16) n = 16;
    if (n < 2 || n & (n - 1)) return;
    outb(ATA_REG_SECCOUNT, n);
    outb(ATA_REG_COMMAND, ATA_CMD_SET_MANY);
    if (ata_wait_bsy() == 0 && !(inb(ATA_REG_STATUS) & ATA_STATUS_ERR)) ata_together[slave] = n;
}

/* Asking for its status tells the drive that it was heard. */
static void answered(void) { inb(ATA_REG_STATUS); disk_rang(&rang); }

void ata_init(void) {
    klog_info("Initializing ATA driver...");

    outb(ATA_REG_DRIVE, 0xA0);

    if (inb(ATA_REG_STATUS) != 0xFF && ata_wait_bsy() != 0) {     /* 0xFF: no controller, nothing to wait for */
        klog_warn("ATA drive not responding (timeout)");
        ata_available = 0;
        return;
    }

    uint8_t status = inb(ATA_REG_STATUS);
    if (status == 0xFF || status == 0x00) {
        klog_warn("No ATA drive detected");
        ata_available = 0;
        return;
    }

    /* IDENTIFY gives the formatter the actual LBA28 capacity. */
    outb(ATA_REG_DRIVE, 0xA0);
    outb(ATA_REG_SECCOUNT, 0);
    outb(ATA_REG_LBA_LOW, 0);
    outb(ATA_REG_LBA_MID, 0);
    outb(ATA_REG_LBA_HIGH, 0);
    outb(ATA_REG_COMMAND, ATA_CMD_IDENTIFY);
    if (ata_wait_bsy() == 0 && ata_wait_drq() == 0) {
        for (int i = 0; i < 256; i++) {
            uint16_t word = inw(ATA_REG_DATA);
            if (i == 60) ata_sector_count = word;
            if (i == 61) ata_sector_count |= (uint32_t)word << 16;
        }
    }
    ata_find_together(1);
    ata_find_together(0);                       /* last: it stays chosen, and it is there */
    ata_available = 1;
    outb(ATA_PRIMARY_CONTROL, 0);               /* they may come */
    irq14_interrupt(answered);
    interrupts = 1;
    klog_info("ATA driver initialized");
}

int ata_get_drive(void) { return ata_drive_select == 0xF0; }

int ata_is_available(void) {
    return ata_available;
}

uint32_t ata_get_sector_count(void) { return ata_sector_count; }

void ata_select_drive(int slave) {
    ata_drive_select = slave ? 0xF0 : 0xE0;
}

/* One exchange of many steps with a controller that has no numbers for them: two that mix would scramble each other. Others
 * run in the middle of it, so whoever uses a disk has fs_lock(). */
int ata_transfer(uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out) {
    entropy_event(ENTROPY_DISK);
    uint32_t together = ata_together[ata_drive_select == 0xF0];

    if (ata_wait_bsy() != 0) return -1;

    outb(ATA_REG_DRIVE, ata_drive_select | ((lba >> 24) & 0x0F));
    outb(ATA_REG_SECCOUNT, (uint8_t)count);
    outb(ATA_REG_LBA_LOW, (uint8_t)lba);
    outb(ATA_REG_LBA_MID, (uint8_t)(lba >> 8));
    outb(ATA_REG_LBA_HIGH, (uint8_t)(lba >> 16));
    outb(ATA_REG_COMMAND, together > 1 ? (in ? ATA_CMD_READ_MANY : ATA_CMD_WRITE_MANY) : in ? ATA_CMD_READ_PIO : ATA_CMD_WRITE_PIO);

    for (uint32_t n; count; count -= n) {
        n = count < together ? count : together;
        if (ata_wait_bsy() != 0) return -1;
        if (inb(ATA_REG_STATUS) & ATA_STATUS_ERR) {
            klog_error(in ? "ATA read error" : "ATA write error");
            return -1;
        }
        if (ata_wait_drq() != 0) return -1;
        if (in) { insw(ATA_REG_DATA, in, n * 256); in += n * 512; }
        else    { outsw(ATA_REG_DATA, out, n * 256); out += n * 512; }
    }
    if (out) {
        if (ata_wait_bsy() != 0 || (inb(ATA_REG_STATUS) & ATA_STATUS_ERR)) return -1;
        outb(ATA_REG_COMMAND, 0xE7);            /* out of its cache, onto the disk */
        if (ata_wait_bsy() != 0 || (inb(ATA_REG_STATUS) & ATA_STATUS_ERR)) return -1;
    }
    return 0;
}
