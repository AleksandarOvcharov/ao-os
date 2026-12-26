/* Mapping and unmapping single pages. */
#include "vmm_internal.h"
#include "spinlock.h"

static spinlock_t tables = SPINLOCK(LOCK_TABLES);     /* the kernel's own. Those of a program: process_t.space */

static uint64_t copy_table_page(uint64_t src_phys) {
    uint64_t dst = pmm_alloc_page();
    if (!dst) return 0;
    memcpy(phys_to_virt(dst), phys_to_virt(src_phys), PAGE_SIZE);
    return dst;
}

static int ensure_private_entry(uint64_t cr3, uint64_t* table, uint64_t idx, uint64_t flags) {
    if ((cr3 & PTE_ADDR_MASK) == vmm_kernel_pml4) return 0;
    if (!(table[idx] & PTE_PRESENT)) return 0;
    if (table[idx] & PTE_PRIVATE_TABLE) return 0;

    uint64_t child = table[idx] & PTE_ADDR_MASK;
    uint64_t copy = copy_table_page(child);
    if (!copy) return -1;
    table[idx] = copy | ((table[idx] | flags | PTE_PRIVATE_TABLE) & ~PTE_ADDR_MASK);
    return 0;
}

static int map_page(uint64_t cr3, uint64_t virt, uint64_t phys, uint64_t flags) {
    /* Ensure addresses are page-aligned */
    virt &= ~(uint64_t)(PAGE_SIZE - 1);     /* with its upper bits: invlpg wants them */
    phys &= PTE_ADDR_MASK;
    flags &= ~PTE_ADDR_MASK;
    if (flags & PTE_NOCACHE && vmm_nx) flags |= PTE_NX;       /* a device */

    cr3 &= PTE_ADDR_MASK;
    if (!cr3) return -1;
    uint64_t* pml4 = phys_to_virt(cr3);
    /* The kernel's own tables are in every address space and must outlive them all. */
    uint64_t owned = cr3 == vmm_kernel_pml4 ? 0 : PTE_PRIVATE_TABLE;

    /* Determine parent entry flags - propagate PTE_USER if requested */
    uint64_t parent_flags = PTE_PRESENT | PTE_WRITABLE;
    if (flags & PTE_USER) parent_flags |= PTE_USER;

    /* Level 4: PML4 → PDPT */
    uint64_t pml4_idx = PML4_INDEX(virt);
    if (ensure_private_entry(cr3, pml4, pml4_idx, parent_flags) != 0) return -1;
    if (!(pml4[pml4_idx] & PTE_PRESENT)) {
        uint64_t pdpt_page = vmm_alloc_table();
        if (pdpt_page == 0) return -1;
        pml4[pml4_idx] = pdpt_page | parent_flags | owned;
    } else if (flags & PTE_USER) {
        pml4[pml4_idx] |= PTE_USER;
    }
    uint64_t* pdpt = phys_to_virt(pml4[pml4_idx] & PTE_ADDR_MASK);

    /* Level 3: PDPT → PD */
    uint64_t pdpt_idx = PDPT_INDEX(virt);
    if (ensure_private_entry(cr3, pdpt, pdpt_idx, parent_flags) != 0) return -1;
    if (!(pdpt[pdpt_idx] & PTE_PRESENT)) {
        uint64_t pd_page = vmm_alloc_table();
        if (pd_page == 0) return -1;
        pdpt[pdpt_idx] = pd_page | parent_flags | owned;
    } else if (flags & PTE_USER) {
        pdpt[pdpt_idx] |= PTE_USER;
    }
    uint64_t* pd = phys_to_virt(pdpt[pdpt_idx] & PTE_ADDR_MASK);

    /* Level 2: PD → PT
     * If this PD entry is a 2MB huge page, we need to split it first */
    uint64_t pd_idx = PD_INDEX(virt);
    if ((pd[pd_idx] & PTE_PRESENT) && (pd[pd_idx] & PTE_HUGE)) {
        /* Split 2MB page into 512 × 4KB pages */
        uint64_t huge_base = pd[pd_idx] & PTE_ADDR_MASK & ~(HUGE_SIZE - 1);     /* bit 12 is part of the kind of memory */
        uint64_t huge_flags = pd[pd_idx] & ~PTE_ADDR_MASK & ~PTE_HUGE;

        uint64_t pt_page = vmm_alloc_table();
        if (pt_page == 0) return -1;
        uint64_t* pt = phys_to_virt(pt_page);

        /* Fill PT with 512 entries mapping the same physical range */
        for (int i = 0; i < 512; i++) {
            pt[i] = (huge_base + (uint64_t)i * PAGE_SIZE) | huge_flags;
        }

        /* Replace the 2MB PD entry with a pointer to the new PT */
        pd[pd_idx] = pt_page | parent_flags | owned;
    }

    if (!(pd[pd_idx] & PTE_PRESENT)) {
        uint64_t pt_page = vmm_alloc_table();
        if (pt_page == 0) return -1;
        pd[pd_idx] = pt_page | parent_flags | owned;
    } else if (ensure_private_entry(cr3, pd, pd_idx, parent_flags) != 0) {
        return -1;
    } else if (flags & PTE_USER) {
        pd[pd_idx] |= PTE_USER;
    }
    uint64_t* pt = phys_to_virt(pd[pd_idx] & PTE_ADDR_MASK);

    /* Level 1: PT → page */
    uint64_t pt_idx = PT_INDEX(virt);
    pt[pt_idx] = phys | flags | PTE_PRESENT;

    if (cr3 == (vmm_get_cr3() & PTE_ADDR_MASK)) vmm_invlpg(virt);
    return 0;
}

int vmm_map_page_in(uint64_t cr3, uint64_t virt, uint64_t phys, uint64_t flags) {
    if ((cr3 & PTE_ADDR_MASK) != vmm_kernel_pml4) return map_page(cr3, virt, phys, flags);
    uint64_t irq = spin_lock(&tables);
    int r = map_page(cr3, virt, phys, flags);
    spin_unlock(&tables, irq);
    return r;
}

#define DEVICE_BASE 0xFFFF800002000000ull      /* away from anything a program can have */
#define DEVICE_SIZE 0x1000000ull

void* vmm_map_device(uint64_t phys, uint64_t bytes) {
    static uint64_t used;
    if (phys + bytes <= 0x80000000ull && phys + bytes > phys) return (void*)(uintptr_t)phys;
    uint64_t offset = phys & (PAGE_SIZE - 1), size = (offset + bytes + PAGE_SIZE - 1) & ~(uint64_t)(PAGE_SIZE - 1);
    if (phys + bytes <= phys || size > DEVICE_SIZE - used) return 0;
    uint64_t virt = DEVICE_BASE + used;
    for (uint64_t o = 0; o < size; o += PAGE_SIZE)
        if (vmm_map_page_in(vmm_kernel_pml4, virt + o, phys + o, PTE_WRITABLE | PTE_NOCACHE | PTE_WRITETHROUGH) != 0) return 0;
    used += size;
    return (void*)(uintptr_t)(virt + offset);
}

/* Removes the 4 KiB mapping of virt and returns the page it pointed to (0 if none). */
uint64_t vmm_unmap_page_in(uint64_t cr3, uint64_t virt) {
    virt &= ~(uint64_t)(PAGE_SIZE - 1);
    cr3 &= PTE_ADDR_MASK;
    if (!cr3) return 0;
    uint64_t* pml4 = phys_to_virt(cr3);
    if (!(pml4[PML4_INDEX(virt)] & PTE_PRESENT)) return 0;
    uint64_t* pdpt = phys_to_virt(pml4[PML4_INDEX(virt)] & PTE_ADDR_MASK);
    if (!(pdpt[PDPT_INDEX(virt)] & PTE_PRESENT)) return 0;
    uint64_t* pd = phys_to_virt(pdpt[PDPT_INDEX(virt)] & PTE_ADDR_MASK);
    if (!(pd[PD_INDEX(virt)] & PTE_PRESENT) || (pd[PD_INDEX(virt)] & PTE_HUGE)) return 0;
    uint64_t* pt = phys_to_virt(pd[PD_INDEX(virt)] & PTE_ADDR_MASK);
    uint64_t old = pt[PT_INDEX(virt)];
    if (!(old & PTE_PRESENT)) return 0;
    pt[PT_INDEX(virt)] = 0;
    if (cr3 == (vmm_get_cr3() & PTE_ADDR_MASK)) vmm_invlpg(virt);
    return old & PTE_ADDR_MASK;
}

uint64_t vmm_get_physical_in(uint64_t cr3, uint64_t virt) {
    cr3 &= PTE_ADDR_MASK;
    if (!cr3) return 0;
    uint64_t* pml4 = phys_to_virt(cr3);

    uint64_t pml4_idx = PML4_INDEX(virt);
    if (!(pml4[pml4_idx] & PTE_PRESENT)) return 0;
    uint64_t* pdpt = phys_to_virt(pml4[pml4_idx] & PTE_ADDR_MASK);

    uint64_t pdpt_idx = PDPT_INDEX(virt);
    if (!(pdpt[pdpt_idx] & PTE_PRESENT)) return 0;
    uint64_t* pd = phys_to_virt(pdpt[pdpt_idx] & PTE_ADDR_MASK);

    uint64_t pd_idx = PD_INDEX(virt);
    if (!(pd[pd_idx] & PTE_PRESENT)) return 0;

    /* 2MB huge page */
    if (pd[pd_idx] & PTE_HUGE) {
        uint64_t base = pd[pd_idx] & PTE_ADDR_MASK;
        uint64_t offset = virt & 0x1FFFFF;  /* offset within 2MB page */
        return base + offset;
    }

    uint64_t* pt = phys_to_virt(pd[pd_idx] & PTE_ADDR_MASK);
    uint64_t pt_idx = PT_INDEX(virt);
    if (!(pt[pt_idx] & PTE_PRESENT)) return 0;

    uint64_t base = pt[pt_idx] & PTE_ADDR_MASK;
    uint64_t offset = virt & 0xFFF;  /* offset within 4KB page */
    return base + offset;
}

uint64_t vmm_get_physical(uint64_t virt) {
    return vmm_get_physical_in(vmm_kernel_pml4, virt);
}
