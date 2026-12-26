/* Locks between processors (spinlock.h). */
#include "spinlock.h"
#include "entropy.h"
#include "panic.h"
#include "smp.h"

/* Whoever looks first when it is free gets it. Not in the order they came: under a hypervisor the next in line may not
 * be running just then, and everyone would wait for it. */
uint64_t spin_lock(spinlock_t* l) {
    uint64_t flags = arch_irq_save();
    cpu_t* cpu = this_cpu();
    if (cpu->locks >> l->rank) panic("A lock was taken twice, or in the wrong order");
    cpu->locks |= 1u << l->rank;
    while (__sync_lock_test_and_set(&l->taken, 1)) {
        while (l->taken) {
            asm volatile("pause");
            tlb_flush_here();           /* its interrupt cannot come in now, and who asked waits for us */
        }
    }
    return flags;
}

void spin_unlock(spinlock_t* l, uint64_t flags) {
    if (!l->taken) panic("A lock was given back that nobody had");
    __sync_lock_release(&l->taken);
    this_cpu()->locks &= ~(1u << l->rank);
    arch_irq_restore(flags);
}
