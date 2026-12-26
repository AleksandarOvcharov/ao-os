/* Validating pointers that user programs hand to the kernel, and copying what they point to. */
#include "syscall_internal.h"
#include "pmm.h"
#include "thread.h"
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

/* Another thread may give the memory away between the check and the copy: process_fault_in_kernel(). */
static void copy(void* to, const void* from, uint64_t size) {
    uint64_t words = size / 8;
    user_access_begin();
    asm volatile("rep movsq; mov %3, %%rcx; rep movsb" : "+D"(to), "+S"(from), "+&c"(words) : "r"(size % 8) : "memory");
    user_access_end();
}

int copy_from_user(void* to, uint64_t from, uint64_t size) {
    if (!user_buf_ok(from, size)) return -1;
    copy(to, (const void*)(uintptr_t)from, size);
    return 0;
}

int copy_to_user(uint64_t to, const void* from, uint64_t size) {
    if (!user_out_ok(to, size)) return -1;
    copy((void*)(uintptr_t)to, from, size);
    return 0;
}

/* The thread's own buffer in the kernel, for data on its way to or from the program: a disk or a network may take
 * long, and never sees the program's memory. *size: how much is wanted; what there is, which can be less.
 * It is the thread's until its end, also if that comes while it waits. 0: no memory. */
void* user_piece(uint32_t* size) {
    process_t* t = thread_current();
    uint32_t pages = *size > PIECE_MAX ? PIECE_MAX / PAGE_SIZE : *size ? (*size + PAGE_SIZE - 1) / PAGE_SIZE : 1;
    if (t->piece_pages < pages) {
        uint32_t had = t->piece_pages;
        t->piece_pages = 0;                     /* first: whoever ends it now must not free it too */
        pmm_free_pages(t->piece, had);
        while (pages && !(t->piece = pmm_alloc_pages(pages))) pages /= 2;
        if (!pages) return 0;
        t->piece_pages = pages;
    }
    if (*size > t->piece_pages * PAGE_SIZE) *size = t->piece_pages * PAGE_SIZE;
    return (void*)(uintptr_t)t->piece;
}

/* A copy of all of it at once, for user_whole_free(). 0: not the program's memory, or not enough of our own.
 * shortcut: in one piece of free memory; from page to page when programs save files that large */
void* user_whole(uint64_t addr, uint32_t size) {
    uint64_t at = pmm_alloc_pages(((uint64_t)size + PAGE_SIZE) / PAGE_SIZE);        /* one also for nothing */
    if (at && copy_from_user((void*)(uintptr_t)at, addr, size) != 0) {
        user_whole_free((void*)(uintptr_t)at, size);
        return 0;
    }
    return (void*)(uintptr_t)at;
}

void user_whole_free(void* whole, uint32_t size) {
    pmm_free_pages((uint64_t)(uintptr_t)whole, ((uint64_t)size + PAGE_SIZE) / PAGE_SIZE);
}

static char char_at(uint64_t addr) {
    user_access_begin();
    char c = *(const volatile char*)(uintptr_t)addr;
    user_access_end();
    return c;
}

/* Copies a string of less than size characters: its length, or -1. Names are used only from a copy, because
 * another thread may change them at any time. */
long user_str_copy(char* out, uint64_t addr, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        if ((i == 0 || (addr + i) % 4096 == 0) && !user_buf_ok(addr + i, 1)) return -1;
        out[i] = char_at(addr + i);
        if (!out[i]) return (long)i;
    }
    return -1;
}

/* Validates a NUL-terminated user string and returns its length, or -1 if
 * it isn't fully readable by the calling process within SYSCALL_MAX_STR. */
long user_str_len(uint64_t addr) {
    for (uint64_t i = 0; i < SYSCALL_MAX_STR; i++) {
        if ((i == 0 || (addr + i) % 4096 == 0) && !user_buf_ok(addr + i, 1)) return -1;
        if (!char_at(addr + i)) return (long)i;
    }
    return -1;
}
