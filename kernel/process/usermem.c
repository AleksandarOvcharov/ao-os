/* Mapping, filling and zeroing a user process's memory. */
#include "process_internal.h"

int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags) {
    if (!p || !p->is_user || !p->cr3) return -1;

    /* Idempotency check: skip only if this page is already a *real* user
     * mapping. Every process's page tables start as a copy of the kernel's
     * own (vmm_create_address_space), which identity-maps the low address
     * range used by USER_CODE_BASE/USER_STACK_BASE/USER_API_BASE/
     * USER_ARGV_BASE as present+writable but NOT PTE_USER. Checking mere
     * presence here (as before) treated that inherited kernel mapping as
     * "already set up" and returned success without ever calling
     * vmm_map_page_in() - so the page kept its kernel-only permissions and
     * every ring 3 process page-faulted on first access to its own code,
     * stack, or args. Checking user-accessibility instead of presence
     * ensures we only skip pages *this* function already mapped. */
    if (vmm_user_range_ok(p->cr3, virt & ~(PAGE_SIZE - 1), 1)) return 0;
    if (p->user_page_count >= PROCESS_MAX_USER_PAGES) return -1;

    uint64_t phys = pmm_alloc_page();
    if (!phys) return -1;
    memset((void*)(uintptr_t)phys, 0, PAGE_SIZE);

    if (vmm_map_page_in(p->cr3, virt, phys, flags | PTE_USER) != 0) {
        pmm_free_page(phys);
        return -1;
    }

    p->user_pages[p->user_page_count++] = phys;
    return 0;
}

int process_unmap_user_page(process_t* p, uint64_t virt) {
    if (!p || !p->is_user || !p->cr3) return -1;
    uint64_t phys = vmm_unmap_page_in(p->cr3, virt);
    if (!phys) return -1;
    for (int i = 0; i < p->user_page_count; i++) {
        if (p->user_pages[i] == phys) {
            p->user_pages[i] = p->user_pages[--p->user_page_count];
            break;
        }
    }
    pmm_free_page(phys);
    return 0;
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

int process_setup_user_args(process_t* p, const char* full_cmd) {
    if (!p || !full_cmd) return -1;

    uint8_t page[PAGE_SIZE];
    memset(page, 0, sizeof(page));

    uint64_t* base = (uint64_t*)page;
    char* strbuf = (char*)(page + 8 + 16 * 8);
    int strbuf_pos = 0;
    int argc = 0;
    const char* s = full_cmd;

    while (*s && argc < 16 && strbuf_pos < (int)(PAGE_SIZE - 8 - 16 * 8 - 1)) {
        while (*s == ' ') s++;
        if (!*s) break;
        const char* tok = s;
        while (*s && *s != ' ') s++;
        int len = (int)(s - tok);
        if (strbuf_pos + len + 1 >= (int)(PAGE_SIZE - 8 - 16 * 8)) break;

        base[1 + argc] = USER_ARGV_BASE + 8 + 16 * 8 + (uint64_t)strbuf_pos;
        memcpy(strbuf + strbuf_pos, tok, (size_t)len);
        strbuf_pos += len;
        strbuf[strbuf_pos++] = '\0';
        argc++;
    }
    base[0] = (uint64_t)argc;
    return process_write_user(p, USER_ARGV_BASE, page, PAGE_SIZE);
}
