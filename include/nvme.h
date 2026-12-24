#ifndef NVME_H
#define NVME_H

#include <stdint.h>

/* The SSD of computers since about 2015, straight on PCI Express (kernel/drivers/storage/nvme.c). */
void     nvme_init(void);
uint32_t nvme_sectors(void);                /* 0: there is none */
int      nvme_read(uint32_t lba, uint8_t* buffer);
int      nvme_write(uint32_t lba, const uint8_t* buffer);

#endif
