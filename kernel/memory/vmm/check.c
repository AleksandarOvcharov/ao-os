/* What a program may touch. */
#include "vmm_internal.h"

/* Lowest address that is not in the canonical lower half. The table walk below
 * only looks at bits 0..47, so without this check 0x0001000000200000 would
 * pass as 0x200000 and then raise #GP when the kernel dereferenced it. */
#define USER_ADDR_LIMIT 0x0000800000000000ULL

/* Returns 1 if the single 4KB page containing `virt` is present and has all of
 * `need` (PTE_USER, plus PTE_WRITABLE for output buffers) at every level of the
 * walk, 0 otherwise. A page that is merely *present* (e.g. a kernel mapping
 * seeded into every process's address space) must not be treated as
 * user-accessible. */
static int vmm_user_page_ok(uint64_t cr3, uint64_t virt, uint64_t need) {
    cr3 &= PTE_ADDR_MASK;
    if (!cr3 || virt >= USER_ADDR_LIMIT) return 0;
    need |= PTE_PRESENT | PTE_USER;
    uint64_t* pml4 = phys_to_virt(cr3);

    uint64_t pml4_idx = PML4_INDEX(virt);
    if ((pml4[pml4_idx] & need) != need) return 0;
    uint64_t* pdpt = phys_to_virt(pml4[pml4_idx] & PTE_ADDR_MASK);

    uint64_t pdpt_idx = PDPT_INDEX(virt);
    if ((pdpt[pdpt_idx] & need) != need) return 0;
    uint64_t* pd = phys_to_virt(pdpt[pdpt_idx] & PTE_ADDR_MASK);

    uint64_t pd_idx = PD_INDEX(virt);
    if ((pd[pd_idx] & need) != need) return 0;

    if (pd[pd_idx] & PTE_HUGE) return 1;  /* 2MB page, already checked */

    uint64_t* pt = phys_to_virt(pd[pd_idx] & PTE_ADDR_MASK);
    uint64_t pt_idx = PT_INDEX(virt);
    return (pt[pt_idx] & need) == need;
}

static int user_range(uint64_t cr3, uint64_t virt, uint64_t size, uint64_t need) {
    if (size == 0) return 0;
    if (virt + size < virt) return 0;  /* overflow */

    uint64_t page = virt & ~(uint64_t)(PAGE_SIZE - 1);
    uint64_t end = virt + size;
    for (; page < end; page += PAGE_SIZE) {
        if (!vmm_user_page_ok(cr3, page, need)) return 0;
    }
    return 1;
}

/* Validates that every byte in [virt, virt+size) belongs to a page mapped
 * PTE_USER in the given address space. size == 0 is rejected: callers must
 * not use a zero-length range to skip validation. Returns 1 if the whole
 * range is user-accessible, 0 otherwise (including on virt+size overflow). */
int vmm_user_range_ok(uint64_t cr3, uint64_t virt, uint64_t size) {
    return user_range(cr3, virt, size, 0);
}

/* Same, for buffers the kernel is going to write into: a write to a read-only
 * page would stop the system. */
int vmm_user_range_writable(uint64_t cr3, uint64_t virt, uint64_t size) {
    return user_range(cr3, virt, size, PTE_WRITABLE);
}
