/* One way to all disks: ATA, USB, eMMC, NVMe and SATA */
#include "disk.h"
#include "ahci.h"
#include "ata.h"
#include "bootlayout.h"
#include "gpt.h"
#include "mmc.h"
#include "nvme.h"
#include "string.h"
#include "usb.h"

static uint32_t selected, chosen = DISK_NONE, boot_start, boot_sectors;

static uint32_t sectors_of(uint32_t disk) {
    return disk < 2 ? ata_get_sector_count() : disk == DISK_MMC ? mmc_sectors() : disk == DISK_NVME ? nvme_sectors() :
           disk >= DISK_SATA ? ahci_sectors(disk - DISK_SATA) : usb_disk_sectors(disk);
}

int disk_is_available(uint32_t disk) { return disk < 2 ? ata_is_available() : sectors_of(disk) != 0; }
void disk_select(uint32_t disk) { selected = disk; if (disk < 2) ata_select_drive((int)disk); }
uint32_t disk_selected(void) { return selected; }
uint32_t disk_get_sector_count(void) { return sectors_of(selected); }

static int transfer(uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out) {
    uint32_t end = selected < 2 ? 1u << 28 : sectors_of(selected);      /* ATA: as far as a command reaches. Only the first drive's size is known */
    if (count > end || lba > end - count) return -1;
    for (uint32_t n; count; lba += n, count -= n) {
        n = count < DISK_MOST ? count : DISK_MOST;
        int r = selected < 2 ? ata_transfer(lba, n, in, out) : selected == DISK_MMC ? mmc_transfer(lba, n, in, out) :
                selected == DISK_NVME ? nvme_transfer(lba, n, in, out) :
                selected >= DISK_SATA ? ahci_transfer(selected - DISK_SATA, lba, n, in, out) : usb_disk_transfer(selected, lba, n, in, out);
        if (r != 0) return -1;
        if (in) in += n * 512; else out += n * 512;
    }
    return 0;
}

int disk_read(uint32_t lba, uint32_t count, uint8_t* buffer) { return transfer(lba, count, buffer, 0); }
int disk_write(uint32_t lba, uint32_t count, const uint8_t* buffer) { return transfer(lba, count, 0, buffer); }
int disk_read_sector(uint32_t lba, uint8_t* buffer) { return disk_read(lba, 1, buffer); }
int disk_write_sector(uint32_t lba, const uint8_t* buffer) { return disk_write(lba, 1, buffer); }

/* The other drivers do it with every write. */
int disk_flush(void) { return selected >= 2 && selected < DISK_MMC ? usb_disk_flush(selected) : 0; }

static int kernel_at(uint32_t start) {
    extern const uint8_t _kernel_start[];       /* code: the same in memory as on the disk */
    uint8_t sector[512];
    return disk_read_sector(start + BOOT_KERNEL_LBA, sector) == 0 && memcmp(sector, _kernel_start, sizeof sector) == 0;
}

static int has_kernel(uint32_t disk) {
    if (!disk_is_available(disk)) return 0;
    disk_select(disk);
    boot_start = 0;
    boot_sectors = sectors_of(disk);
    if (kernel_at(0)) return 1;
    for (int i = gpt_open() - 1; i >= 0; i--)
        if (gpt_partition(i, &boot_start, &boot_sectors) == 0 && boot_sectors > BOOT_RESERVED_SECTORS && kernel_at(boot_start)) return 1;
    return 0;
}

void disk_boot_volume(uint32_t* start, uint32_t* sectors) { *start = boot_start; *sectors = boot_sectors; }
void disk_set_boot(uint32_t disk, uint32_t start, uint32_t sectors) { chosen = disk; boot_start = start; boot_sectors = sectors; }

uint32_t disk_boot(void) {
    if (chosen != DISK_NONE && disk_is_available(chosen)) return chosen;
    uint32_t before = selected, found = has_kernel(0) ? 0 : DISK_NONE;
    for (uint32_t d = usb_disk_next(1); d && found == DISK_NONE; d = usb_disk_next(d)) if (has_kernel(d)) found = d;
    if (found == DISK_NONE && has_kernel(DISK_MMC)) found = DISK_MMC;
    if (found == DISK_NONE && has_kernel(DISK_NVME)) found = DISK_NVME;
    for (uint32_t d = DISK_SATA; d < DISK_SATA + AHCI_DISKS && found == DISK_NONE; d++) if (has_kernel(d)) found = d;
    disk_select(before);
    return found;
}
