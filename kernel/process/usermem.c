/* Mapping, filling and zeroing a user process's memory. */
#include "process_internal.h"
#include "entropy.h"

int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags) {
    if (!p || !p->is_user || !p->cr3) return -1;

    /* Idempotency check: skip only if this page is already a *real* user
     * mapping. Every process's page tables start as a copy of the kernel's
     * own (vmm_create_address_space), which identity-maps the low address
     * range used by USER_CODE_BASE/USER_API_BASE/
     * USER_ARGV_BASE as present+writable but NOT PTE_USER. Checking mere
     * presence here (as before) treated that inherited kernel mapping as
     * "already set up" and returned success without ever calling
     * vmm_map_page_in() - so the page kept its kernel-only permissions and
     * every ring 3 process page-faulted on first access to its own code,
     * stack, or args. Checking user-accessibility instead of presence
     * ensures we only skip pages *this* function already mapped. */
    uint64_t irq = arch_irq_save();             /* its threads may do the same at the same time */
    int result = 0;
    if (!vmm_user_range_ok(p->cr3, virt & ~(PAGE_SIZE - 1), 1)) {
        uint64_t phys = pmm_get_free_pages() > PROCESS_SPARE_PAGES ? pmm_alloc_page() : 0;
        if (phys) memset((void*)(uintptr_t)phys, 0, PAGE_SIZE);
        result = phys && vmm_map_page_in(p->cr3, virt, phys, flags | PTE_USER) == 0 ? 0 : -1;
        if (result == 0) p->page_count++;
        if (phys && result) pmm_free_page(phys);
    }
    arch_irq_restore(irq);
    return result;
}

uint64_t process_forget_page(process_t* p, uint64_t virt) {
    uint64_t irq = arch_irq_save();
    uint64_t phys = vmm_unmap_page_in(p->cr3, virt);
    if (phys) p->page_count--;
    if (phys && p->threads > 1) tlb_flush_others(p->cr3);       /* before anyone else may get the page */
    arch_irq_restore(irq);
    return phys;
}

int process_unmap_user_page(process_t* p, uint64_t virt) {
    if (!p || !p->is_user || !p->cr3) return -1;
    uint64_t irq = arch_irq_save();
    uint64_t phys = process_forget_page(p, virt);
    if (phys) pmm_free_page(phys);
    arch_irq_restore(irq);
    return phys ? 0 : -1;
}

int process_write_user(process_t* p, uint64_t virt, const void* data, uint64_t size) {
    if (!p || !p->cr3 || (!data && size)) return -1;
    const uint8_t* src = (const uint8_t*)data;

    while (size > 0) {
        uint64_t phys = vmm_get_physical_in(p->cr3, virt);
        if (!phys) return -1;

        uint64_t page_left = PAGE_SIZE - (virt & (PAGE_SIZE - 1));
        uint64_t n = size < page_left ? size : page_left;
        memcpy((void*)(uintptr_t)phys, src, (size_t)n);
        virt += n;
        src += n;
        size -= n;
    }
    return 0;
}

int process_zero_user(process_t* p, uint64_t virt, uint64_t size) {
    if (!p || !p->cr3) return -1;

    while (size > 0) {
        uint64_t phys = vmm_get_physical_in(p->cr3, virt);
        if (!phys) return -1;

        uint64_t page_left = PAGE_SIZE - (virt & (PAGE_SIZE - 1));
        uint64_t n = size < page_left ? size : page_left;
        memset((void*)(uintptr_t)phys, 0, (size_t)n);
        virt += n;
        size -= n;
    }
    return 0;
}

/* The page at USER_ARGV_BASE, still zero: argc, 16 pointers, then the words themselves. */
int process_setup_user_args(process_t* p, const char* full_cmd) {
    if (!p || !full_cmd) return -1;

    uint64_t argc = 0, at = USER_ARGV_BASE + 8 + 16 * 8;
    const char *s = full_cmd, *tok;
    int word;

    while (argc < 16 && (word = next_word(&s, &tok)) >= 0) {
        uint64_t len = (uint64_t)word;
        if (at + len + 1 >= USER_ARGV_BASE + PAGE_SIZE) break;

        if (process_write_user(p, USER_ARGV_BASE + 8 + argc * 8, &at, 8) != 0 ||
            process_write_user(p, at, tok, len) != 0) return -1;
        at += len + 1;
        argc++;
    }
    return process_write_user(p, USER_ARGV_BASE, &argc, 8);
}
