/* SYS_SBRK: the program's heap. */
#include "syscall_internal.h"
#include "vmm.h"

#define USER_HEAP_MAX 0x400000      /* a bound; the process's page limit (code, stack, heap) bites first */

/* Moves the break by delta and returns how far the old one was from the
 * heap's start (an address would not fit the int a syscall returns), or -1.
 * Pages above a lowered break go back to the system. */
int sys_sbrk(int64_t delta) {
    process_t* p = process_get_current();
    if (!p || !p->is_user) return -1;
    uint64_t old = p->heap_end;
    if (delta > USER_HEAP_MAX || delta < -USER_HEAP_MAX) return -1;
    uint64_t end = old + (uint64_t)delta;
    if (end < USER_HEAP_BASE || end > USER_HEAP_BASE + USER_HEAP_MAX) return -1;
    if (delta > 0) {
        uint64_t flags = PTE_WRITABLE | (vmm_nx_supported() ? PTE_NX : 0);
        for (uint64_t va = (old + 4095) & ~4095ULL; va < end; va += 4096)
            if (process_map_user_page(p, va, flags) != 0) return -1;
        if (process_zero_user(p, old, (uint64_t)delta) != 0) return -1;
    } else if (delta < 0) {
        for (uint64_t va = (end + 4095) & ~4095ULL; va < old; va += 4096)
            process_unmap_user_page(p, va);
    }
    p->heap_end = end;
    return (int)(old - USER_HEAP_BASE);
}
