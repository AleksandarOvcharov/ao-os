#ifndef MMC_H
#define MMC_H

#include <stdint.h>

/* The eMMC chip that small laptops have instead of a disk (kernel/drivers/storage/mmc.c). */
void     mmc_init(void);
uint32_t mmc_sectors(void);                 /* 0: there is none */
int      mmc_read(uint32_t lba, uint8_t* buffer);
int      mmc_write(uint32_t lba, const uint8_t* buffer);

#endif
