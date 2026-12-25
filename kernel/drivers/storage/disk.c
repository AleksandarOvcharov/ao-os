/* One way to all disks: ATA, USB, eMMC and NVMe */
#include "disk.h"
#include "ata.h"
#include "bootlayout.h"
#include "gpt.h"
#include "mmc.h"
#include "nvme.h"
#include "string.h"
#include "usb.h"

static uint32_t selected, chosen = DISK_NONE, boot_start, boot_sectors;

static uint32_t sectors_of(uint32_t disk) {
    return disk < 2 ? ata_get_sector_count() : disk == DISK_MMC ? mmc_sectors() : disk == DISK_NVME ? nvme_sectors() : usb_disk_sectors(disk);
}

int disk_is_available(uint32_t disk) { return disk < 2 ? ata_is_available() : sectors_of(disk) != 0; }
void disk_select(uint32_t disk) { selected = disk; if (disk < 2) ata_select_drive((int)disk); }
uint32_t disk_selected(void) { return selected; }
uint32_t disk_get_sector_count(void) { return sectors_of(selected); }

int disk_read_sector(uint32_t lba, uint8_t* buffer) {
    if (selected < 2) return ata_read_sector(lba, buffer);
    return selected == DISK_MMC ? mmc_read(lba, buffer) : selected == DISK_NVME ? nvme_read(lba, buffer) : usb_disk_read(selected, lba, buffer);
}

int disk_write_sector(uint32_t lba, const uint8_t* buffer) {
    if (selected < 2) return ata_write_sector(lba, (uint8_t*)(uintptr_t)buffer);
    return selected == DISK_MMC ? mmc_write(lba, buffer) : selected == DISK_NVME ? nvme_write(lba, buffer) : usb_disk_write(selected, lba, buffer);
}

/* The other drivers do it with every sector. */
int disk_flush(void) { return selected >= 2 && selected != DISK_MMC && selected != DISK_NVME ? usb_disk_flush(selected) : 0; }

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
    disk_select(before);
    return found;
}
