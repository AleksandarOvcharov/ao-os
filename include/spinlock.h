#ifndef SPINLOCK_H
#define SPINLOCK_H

/* A lock between processors for a few instructions (kernel/smp/spinlock.c): interrupts are off while somebody has it,
 * and nobody sleeps with it, or waits for the common lock (smp.h).
 *
 * Whoever needs several takes them in this order, from the top, and never two of one kind; the kernel stops when
 * somebody does not. So no two processors can wait for each other. */

#include <stdint.h>

enum {
    LOCK_PROCESSES,         /* the process table: who is there, whose child, its threads and signals (kernel/process/table.c) */
    LOCK_HANDLES,           /* the handles of a program */
    LOCK_PIPE,
    LOCK_NET,               /* the whole network: net_lock() */
    LOCK_SPACE,             /* a program's memory: its areas and page tables. A copy to or from it may need it, so no lock below is
                               held then */
    LOCK_WORDS,             /* words that threads wait for: kernel/thread/word.c */
    LOCK_SHARED,            /* which shared memory there is */
    LOCK_FILES,             /* a part of what was read from files: kernel/fs/cache.c */
    LOCK_DEVICE,            /* a disk's registers */
    LOCK_DISK,              /* whether the disk has answered: kernel/drivers/storage/pause.c */
    LOCK_MUTEX,             /* who has a sleeping lock: kmutex.h, fs_lock() */
    LOCK_THREAD,            /* what one thread does, and where */
    LOCK_QUEUE,             /* the threads that wait for one processor */
    LOCK_TABLES,            /* the kernel's page tables */
    LOCK_HEAP,              /* kmalloc() */
    LOCK_PAGES,             /* which memory is free: kernel/memory/pmm.c */
    LOCK_RANDOM,            /* the key of the random numbers */
    LOCK_ENTROPY,
    LOCK_PORTS,             /* a device that is asked in two steps: the clocks, the serial port */
};

typedef struct {
    volatile uint32_t taken;
    uint32_t rank;          /* its place above */
} spinlock_t;
#define SPINLOCK(rank) { 0, rank }

uint64_t spin_lock(spinlock_t* l);                      /* the flags as they were, for spin_unlock() */
void spin_unlock(spinlock_t* l, uint64_t flags);

#endif
