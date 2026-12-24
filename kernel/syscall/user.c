/* Validating pointers that user programs hand to the kernel. */
#include "syscall_internal.h"
#include "vmm.h"

/* Longest NUL-terminated string (filename, print message, ...) a syscall
 * will scan for from user memory before giving up. */
#define SYSCALL_MAX_STR 4096

/* True if [addr, addr+len) lies entirely in memory the calling user process
 * can itself read/write. Must be checked before the kernel dereferences any
 * pointer a syscall receives from ring 3 - otherwise a process can hand in
 * a kernel address and use the syscall as a read/write gadget into kernel
 * memory. A zero-length range is accepted without touching any page. */
int user_buf_ok(uint64_t addr, uint64_t len) {
    if (len == 0) return 1;
    process_t* p = process_get_current();
    if (!p || !p->is_user) return 0;
    return process_touch(addr, len) == 0;
}

/* user_buf_ok() for buffers the kernel writes into: they must also be
 * writable by the process (not its code or read-only data). */
int user_out_ok(uint64_t addr, uint64_t len) {
    if (len == 0) return 1;
    process_t* p = process_get_current();
    if (!p || !p->is_user) return 0;
    return process_touch(addr, len) == 0 && vmm_user_range_writable(p->cr3, addr, len);
}

/* Copies a string of less than size characters: its length, or -1. Names are used only from a copy, because
 * another thread may change them at any time. */
long user_str_copy(char* out, uint64_t addr, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        if ((i == 0 || (addr + i) % 4096 == 0) && !user_buf_ok(addr + i, 1)) return -1;
        out[i] = *(const volatile char*)(uintptr_t)(addr + i);
        if (!out[i]) return (long)i;
    }
    return -1;
}

/* Validates a NUL-terminated user string and returns its length, or -1 if
 * it isn't fully readable by the calling process within SYSCALL_MAX_STR. */
long user_str_len(uint64_t addr) {
    for (uint64_t i = 0; i < SYSCALL_MAX_STR; i++) {
        if ((i == 0 || (addr + i) % 4096 == 0) && !user_buf_ok(addr + i, 1)) return -1;
        if (*(const char*)(uintptr_t)(addr + i) == '\0') return (long)i;
    }
    return -1;
}
