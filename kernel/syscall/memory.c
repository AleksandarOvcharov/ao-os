/* The program's heap. */
#include "syscall_internal.h"

/* Moves the end of the heap by delta bytes and returns where it was, or -1. */
int64_t sys_sbrk(int64_t delta) {
    process_t* p = process_get_current();
    return p->is_user ? (int64_t)process_heap_move(p, delta) : -1;
}
