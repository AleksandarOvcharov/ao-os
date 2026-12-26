#ifndef VMM_INTERNAL_H
#define VMM_INTERNAL_H

#include "vmm.h"
#include "pmm.h"
#include "string.h"

/* 4-Level Page Table Manager for x86-64.
 *
 * The bootloader sets up identity-mapped 2MB pages for 0-2GB; memory.c adds those for the memory above.
 * We keep that mapping and provide functions to manage individual
 * 4KB pages. The existing 2MB pages remain for efficiency.
 *
 * Page table hierarchy (each table = 4KB, 512 entries × 8 bytes):
 *   PML4 → PDPT → PD → PT → 4KB page
 *                    └→ 2MB page (if PTE_HUGE set)
 */

#define PTE_PRIVATE_TABLE (1ULL << 9)
#define HUGE_SIZE 0x200000ULL

extern uint64_t vmm_kernel_pml4;
extern int vmm_nx;                      /* pages can be marked as not to be run */

/* Since we're identity-mapped, phys addr == virt addr for kernel memory */
static inline uint64_t* phys_to_virt(uint64_t phys) {
    return (uint64_t*)(uintptr_t)phys;
}

uint64_t vmm_alloc_table(void);

#endif
