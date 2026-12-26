/* Sleeping locks. A thread that has one is not ended before it gave it back (signal_interrupted()). */
#include "kmutex.h"
#include "entropy.h"
#include "panic.h"
#include "process.h"
#include "thread.h"

static spinlock_t lock = SPINLOCK(LOCK_MUTEX);         /* of all of them */

void kmutex_lock(kmutex_t* m) {
    process_t* me = thread_current();
    uint64_t flags = spin_lock(&lock);
    if (m->owner == me) panic("A kernel lock was taken twice");
    me->holds++;                        /* already now: a signal does not end the wait, and is not forgotten either */
    while (m->owner) process_wait_on(m, &lock);
    m->owner = me;
    spin_unlock(&lock, flags);
}

void kmutex_unlock(kmutex_t* m) {
    uint64_t flags = spin_lock(&lock);
    if (m->owner != thread_current()) panic("A kernel lock was given back by another thread");
    m->owner->holds--;
    m->owner = 0;
    process_wake_all(m);
    spin_unlock(&lock, flags);
}
