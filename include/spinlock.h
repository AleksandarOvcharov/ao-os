#ifndef SPINLOCK_H
#define SPINLOCK_H

/* A lock between processors for a few instructions (kernel/smp/spinlock.c): interrupts are off while somebody has it,
 * and nobody sleeps with it, or waits for the kernel (smp.h).
 *
 * Whoever needs several takes them in this order, from the top, and never two of one kind; the kernel stops when
 * somebody does not. So no two processors can wait for each other. */

#include <stdint.h>

enum {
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
