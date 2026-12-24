/* Sleeping locks. A thread that has one is not ended before it gave it back (signal_interrupted()). */
#include "kmutex.h"
#include "entropy.h"
#include "panic.h"
#include "process.h"
#include "thread.h"

void kmutex_lock(kmutex_t* m) {
    process_t* me = thread_current();
    uint64_t flags = arch_irq_save();
    if (m->owner == me) panic("A kernel lock was taken twice");
    while (m->owner) process_wait_on(m);
    m->owner = me;
    me->holds++;
    arch_irq_restore(flags);
}

void kmutex_unlock(kmutex_t* m) {
    uint64_t flags = arch_irq_save();
    if (m->owner != thread_current()) panic("A kernel lock was given back by another thread");
    m->owner->holds--;
    m->owner = 0;
    process_wake_all(m);
    arch_irq_restore(flags);
}
