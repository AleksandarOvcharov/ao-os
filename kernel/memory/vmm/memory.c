/* Memory above the 2 GiB that the bootloader maps, at its own address like the rest. Every program's tables begin
 * as a copy of the kernel's, and what a program has is below 8 MiB or from PMM_TOP on: it never hides this. */
#include "vmm_internal.h"

static uint64_t* table_at(uint64_t* entry) {
    if (!(*entry & PTE_PRESENT)) {
        uint64_t table = vmm_alloc_table();
        if (!table) return 0;
        *entry = table | PTE_PRESENT | PTE_WRITABLE;
    }
    return phys_to_virt(*entry & PTE_ADDR_MASK);
}

static int map_huge(uint64_t at, uint64_t flags) {
    uint64_t* pdpt = table_at(&phys_to_virt(vmm_kernel_pml4)[PML4_INDEX(at)]);
    uint64_t* pd = pdpt ? table_at(&pdpt[PDPT_INDEX(at)]) : 0;
    if (!pd) return -1;
    pd[PD_INDEX(at)] = at | flags | PTE_PRESENT | PTE_HUGE;     /* also where the framebuffer's gigabyte was mapped as a device */
    return 0;
}

void vmm_map_memory(void) {
    uint64_t flags = PTE_WRITABLE | (vmm_nx ? PTE_NX : 0);
    const e820_entry_t* e = pmm_get_e820_entries();
    for (uint32_t i = 0; i < pmm_get_e820_count(); i++, e++) {
        if (e->type != E820_USABLE || e->base >= PMM_TOP) continue;
        uint64_t end = e->length < PMM_TOP - e->base ? e->base + e->length : PMM_TOP;
        uint64_t from = e->base > PMM_MAPPED ? (e->base + PAGE_SIZE - 1) & PTE_ADDR_MASK : PMM_MAPPED, at = from;
        end &= PTE_ADDR_MASK;
        while (at < end) {
            int whole = at % HUGE_SIZE == 0 && end - at >= HUGE_SIZE;
            if ((whole ? map_huge(at, flags) : vmm_map_page_in(vmm_kernel_pml4, at, at, flags)) != 0) break;
            at += whole ? HUGE_SIZE : PAGE_SIZE;
        }
        if (at == from) continue;
        vmm_set_cr3(vmm_kernel_pml4);       /* it forgets how this was mapped before */
        pmm_add(from, at);
    }
}
