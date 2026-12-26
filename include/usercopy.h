#ifndef USERCOPY_H
#define USERCOPY_H

/* The only ways to a program's memory (kernel/syscall/user.c). With SMAP the processor stops the kernel when it
 * touches such a page otherwise. Physical addresses, as process_write_user() uses, are not a program's pages. */

#include <stdint.h>

/* Both check the whole range first, for the current program. 0, or -1. */
int copy_from_user(void* to, uint64_t from, uint64_t size);
int copy_to_user(uint64_t to, const void* from, uint64_t size);

/* For work that goes over much of checked memory at once, where a copy would cost too much. Nothing in between may
 * sleep. An interrupt closes it for itself and opens it again on its way back. */
extern uint8_t cpu_smap;                /* protect.c: the processor has it, and it is on */
static inline void user_access_begin(void) { if (cpu_smap) asm volatile("stac" ::: "memory", "cc"); }
static inline void user_access_end(void) { if (cpu_smap) asm volatile("clac" ::: "memory", "cc"); }

#endif
