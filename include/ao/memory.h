#ifndef AO_MEMORY_H
#define AO_MEMORY_H

/* The heap and mappings */

#include "ao/base.h"

/* Moves the end of the heap by delta bytes and returns where it was before, or (void*)-1 if there is not
 * that much memory (or 1 GiB is reached). It is somewhere else at each start. New memory is zero, and is
 * taken only when it is touched; memory above a lowered end is given back. */
static inline void* ao_sbrk(long delta) {
    return (void*)syscall(SYS_SBRK, (uint64_t)delta, 0, 0);
}

/* size bytes of memory apart from the heap, up to eight at a time: zeros if file is 0, else what is in the
 * file, read only where it is touched, with zeros after its end. Changing it does not change the file.
 * Returns the address, or (void*)-1. ao_munmap() gives it back. */
static inline void* ao_mmap(const char* file, size_t size) {
    return (void*)syscall(SYS_MMAP, (uintptr_t)file, size, 0);
}

static inline int ao_munmap(void* start) {
    return syscall(SYS_MUNMAP, (uintptr_t)start, 0, 0);
}

#endif
