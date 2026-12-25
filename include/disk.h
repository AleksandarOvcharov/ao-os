#ifndef DISK_H
#define DISK_H

#include <stdint.h>

/* All disks: 0 and 1 are the ATA master and slave, DISK_MMC is the eMMC, DISK_NVME the NVMe drive, those on USB have the numbers between. A number is never
 * given to another disk: what was opened on a stick does not end up on the next one in the same port. */
#define DISK_NONE 0xFFFFFFFFu
#define DISK_MMC  0x80000000u       /* these two are used only when AO OS started from it or was installed on them: they may hold another system */
#define DISK_NVME 0x80000001u

int disk_is_available(uint32_t disk);
void disk_select(uint32_t disk);                /* the calls below are about this one */
uint32_t disk_selected(void);
uint32_t disk_get_sector_count(void);
int disk_read_sector(uint32_t lba, uint8_t* buffer);
int disk_write_sector(uint32_t lba, const uint8_t* buffer);
int disk_flush(void);                           /* what was written is on the disk now, and not in a cache of it */
uint32_t disk_boot(void);                       /* the one with the kernel that runs now, or DISK_NONE */
void disk_boot_volume(uint32_t* start, uint32_t* sectors);     /* where on disk_boot() AO OS is: all of it, or a partition */
void disk_set_boot(uint32_t disk, uint32_t start, uint32_t sectors);   /* from now on it is this one: AO OS was installed there */

#endif
