/* One way to all disks: ATA and USB */
#include "disk.h"
#include "ata.h"
#include "bootlayout.h"
#include "string.h"
#include "usb.h"

static uint32_t selected;

int disk_is_available(uint32_t disk) { return disk < 2 ? ata_is_available() : usb_disk_sectors(disk) != 0; }
void disk_select(uint32_t disk) { selected = disk; if (disk < 2) ata_select_drive((int)disk); }
uint32_t disk_selected(void) { return selected; }
uint32_t disk_get_sector_count(void) { return selected < 2 ? ata_get_sector_count() : usb_disk_sectors(selected); }

int disk_read_sector(uint32_t lba, uint8_t* buffer) {
    return selected < 2 ? ata_read_sector(lba, buffer) : usb_disk_read(selected, lba, buffer);
}

int disk_write_sector(uint32_t lba, const uint8_t* buffer) {
    return selected < 2 ? ata_write_sector(lba, (uint8_t*)(uintptr_t)buffer) : usb_disk_write(selected, lba, buffer);
}

static int has_kernel(uint32_t disk) {
    extern const uint8_t _kernel_start[];       /* code: the same in memory as on the disk */
    uint8_t sector[512];
    if (!disk_is_available(disk)) return 0;
    disk_select(disk);
    return disk_read_sector(BOOT_KERNEL_LBA, sector) == 0 && memcmp(sector, _kernel_start, sizeof sector) == 0;
}

uint32_t disk_boot(void) {
    uint32_t before = selected, found = has_kernel(0) ? 0 : DISK_NONE;
    for (uint32_t d = usb_disk_next(1); d && found == DISK_NONE; d = usb_disk_next(d)) if (has_kernel(d)) found = d;
    disk_select(before);
    return found;
}
