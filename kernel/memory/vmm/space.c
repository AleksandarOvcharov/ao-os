/* The processor's side of paging, and whole address spaces. */
#include "vmm_internal.h"
#include "klog.h"
#include "cpu.h"

uint64_t vmm_kernel_pml4 = 0;
int vmm_nx = 0;

void vmm_invlpg(uint64_t addr) {
    asm volatile("invlpg (%0)" :: "r"(addr) : "memory");
}

uint64_t vmm_get_cr3(void) {
    uint64_t cr3;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

void vmm_set_cr3(uint64_t cr3) {
    asm volatile("mov %0, %%cr3" :: "r"(cr3 & PTE_ADDR_MASK) : "memory");
}

/* Allocate a zeroed page for use as a page table */
uint64_t vmm_alloc_table(void) {
    uint64_t page = pmm_alloc_page();
    if (page == 0) return 0;
    memset(phys_to_virt(page), 0, PAGE_SIZE);
    return page;
}

#define IA32_EFER     0xC0000080
#define EFER_NXE      (1ULL << 11)

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

static inline void wrmsr(uint32_t msr, uint64_t value) {
    asm volatile("wrmsr" :: "c"(msr), "a"((uint32_t)value), "d"((uint32_t)(value >> 32)));
}

void vmm_init(void) {
    /* Use the bootloader's existing PML4 (identity-mapped 0-2GB with 2MB pages).
     * We manage it in-place rather than allocating a new one, which avoids
     * any risk of a bad CR3 switch during early boot. The VMM API (map/unmap)
     * works directly on these page tables. */
    vmm_kernel_pml4 = vmm_get_cr3() & PTE_ADDR_MASK;

    /* PTE_NX (bit 63) is reserved, not "ignored", when EFER.NXE=0 - setting
     * it on an entry used for translation would fault every access through
     * that entry. Only start handing it out once the CPU has NX and we've
     * actually turned EFER.NXE on. */
    if (cpu_get_info()->ext_features & CPU_EXT_NX) {
        wrmsr(IA32_EFER, rdmsr(IA32_EFER) | EFER_NXE);
        vmm_nx = 1;
        klog_info("NX (no-execute) page protection enabled");
    } else {
        klog_warn("CPU has no NX support - user pages cannot be marked non-executable");
    }

    klog_info("VMM initialized with 4-level paging");
}

int vmm_nx_supported(void) {
    return vmm_nx;
}

uint64_t vmm_get_kernel_cr3(void) {
    return vmm_kernel_pml4;
}

uint64_t vmm_create_address_space(void) {
    uint64_t pml4_page = vmm_alloc_table();
    if (!pml4_page) return 0;

    /* Copy kernel mappings. Private process mappings are installed with
     * copy-on-map of intermediate page-table levels below. */
    memcpy(phys_to_virt(pml4_page), phys_to_virt(vmm_kernel_pml4), PAGE_SIZE);
    return pml4_page;
}

/* level 0: a page table, whose entries are pages */
static void free_private_tables(uint64_t table_phys, int level) {
    uint64_t* table = phys_to_virt(table_phys);
    for (int i = 0; i < 512; i++) {
        /* What the kernel has there too stays: tables without the mark, pages a program cannot use. */
        uint64_t own = PTE_PRESENT | (level ? PTE_PRIVATE_TABLE : PTE_USER);
        if ((table[i] & own) != own) continue;

        uint64_t child = table[i] & PTE_ADDR_MASK;
        if (level) free_private_tables(child, level - 1);
        pmm_free_page(child);
        table[i] = 0;
    }
}

void vmm_destroy_address_space(uint64_t cr3) {
    cr3 &= PTE_ADDR_MASK;
    if (!cr3 || cr3 == vmm_kernel_pml4) return;
    free_private_tables(cr3, 3);
    pmm_free_page(cr3);
}
