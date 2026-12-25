#ifndef MMC_H
#define MMC_H

#include <stdint.h>

/* The eMMC chip that small laptops have instead of a disk (kernel/drivers/storage/mmc.c). */
void     mmc_init(void);
uint32_t mmc_sectors(void);                 /* 0: there is none */
int      mmc_transfer(uint32_t lba, uint32_t count, uint8_t* in, const uint8_t* out);

#endif
