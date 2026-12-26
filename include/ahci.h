#ifndef AHCI_H
#define AHCI_H

#include <stdint.h>

/* SATA disks behind an AHCI controller, as in every PC since about 2008 (kernel/drivers/storage/ahci.c). */
#define AHCI_DISKS 4

void     ahci_init(void);
uint32_t ahci_sectors(uint32_t disk);       /* 0: there is none with this number */
int      ahci_transfer(uint32_t disk, uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out);

#endif
