#ifndef AO_BASE_H
#define AO_BASE_H

/* Types, the system call itself and what a program may do */


typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned long uint64_t;
typedef int int32_t;
typedef unsigned long size_t;
typedef unsigned long uintptr_t;

#include "calls.h"

/* What the program needs, once in one of its files: AO_NEEDS(AO_READ | AO_NET); or AO_NEEDS(0);
 * Everything else then fails, for the programs it starts too, so that a mistake in it cannot be used for
 * more. Without this line it may do everything. The screen, the keys and memory are always allowed. */
#define AO_READ  1              /* open files, look into folders */
#define AO_WRITE 2              /* make, change and delete files and folders */
#define AO_START 4              /* start programs */
#define AO_NET   8              /* the network */
#define AO_DISK  16             /* install AO OS on a disk (ao/install.h) */
#define AO_NEEDS(what) const uint32_t ao_needs __attribute__((section(".ao_needs"), used)) = (what)

// Raw syscall: rax=num, rbx=arg1, rcx=arg2, rdx=arg3, returns rax
static inline long syscall(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    long ret;
    __asm__ volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(num), "b"(arg1), "c"(arg2), "d"(arg3)
        : "memory"
    );
    return ret;
}

#endif
