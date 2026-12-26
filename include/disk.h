#ifndef DISK_H
#define DISK_H

#include <stdint.h>
#include "timer.h"

/* Reading and writing is for whoever has fs_lock(): others may run while a disk works.
 * All disks: 0 and 1 are the ATA master and slave, DISK_MMC is the eMMC, DISK_NVME the NVMe drive, DISK_SATA and the next ones the SATA disks, those on USB have the numbers between. A number is never
 * given to another disk: what was opened on a stick does not end up on the next one in the same port. */
#define DISK_NONE 0xFFFFFFFFu
#define DISK_MMC  0x80000000u       /* these and the next are used only when AO OS started from it or was installed on them: they may hold another system */
#define DISK_NVME 0x80000001u
#define DISK_SATA 0x80000002u       /* up to AHCI_DISKS */

int disk_is_available(uint32_t disk);
void disk_select(uint32_t disk);                /* the calls below are about this one */
uint32_t disk_selected(void);
uint32_t disk_get_sector_count(void);
int disk_read(uint32_t lba, uint32_t count, uint8_t* buffer);         /* so many sectors, any number. An error may come after some of them */
int disk_write(uint32_t lba, uint32_t count, const uint8_t* buffer);
int disk_read_sector(uint32_t lba, uint8_t* buffer);
int disk_write_sector(uint32_t lba, const uint8_t* buffer);
int disk_flush(void);                           /* what was written is on the disk now, and not in a cache of it */
#define DISK_MOST 128u                          /* sectors in one command of any driver */
uint32_t disk_boot(void);                       /* the one with the kernel that runs now, or DISK_NONE */
void disk_boot_volume(uint32_t* start, uint32_t* sectors);     /* where on disk_boot() AO OS is: all of it, or a partition */
void disk_set_boot(uint32_t disk, uint32_t start, uint32_t sectors);   /* from now on it is this one: AO OS was installed there */

/* For the drivers, again and again while they wait: others may run meanwhile if interrupts are on. -1 once it took longer than ms.
 * rang: 0 before the command is given, and the disk's interrupt calls disk_rang() with it; then the caller sleeps until that. Null: it has none. */
int disk_pause(stopwatch_t* t, int ms, volatile int* rang);
void disk_rang(volatile int* rang);

#endif
