#ifndef IOMMU_H
#define IOMMU_H

#include <stdint.h>
#include "pci.h"

/* The IOMMU (Intel VT-d) stands between the devices and the memory. Once it is on, a device reaches only what
 * its driver has given it here, and one without a driver reaches nothing. Without an IOMMU all of this works
 * as well, but nothing is kept from anybody. */
void iommu_init(void);
int iommu_active(void);

/* Zeroed pages in one piece that the driver and the device share; 0: there are none. Not for interrupts. */
uint64_t dma_alloc(const pci_device_t* dev, uint64_t pages);
void dma_free(const pci_device_t* dev, uint64_t address, uint64_t pages);
/* Shares whole pages that the kernel already has. 0 or -1. */
int iommu_allow(const pci_device_t* dev, uint64_t address, uint64_t bytes);

/* What it has stopped so far: how many times, and the last one's device (bus << 8 | slot << 3 | function). */
void iommu_check(void);         /* once a second */
uint32_t iommu_stopped(uint16_t* source);

#endif
