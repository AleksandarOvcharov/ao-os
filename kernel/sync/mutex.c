/* Sleeping locks. A thread that has one is not ended before it gave it back (signal_interrupted()). */
#include "kmutex.h"
#include "entropy.h"
#include "panic.h"
#include "process.h"
#include "thread.h"

static spinlock_t lock = SPINLOCK(LOCK_MUTEX);         /* for those who have to wait, for any of them */

/* One that waits says so and then looks at the owner; who gives it back clears the owner and then looks whether somebody
 * waits. So at least one of the two sees the other, and a free one costs no lock that all share. */
void kmutex_lock(kmutex_t* m) {
    process_t* me = thread_current();
    if (m->owner == me) panic("A kernel lock was taken twice");
    me->holds++;                        /* already now: a signal does not end the wait, and is not forgotten either */
    if (__sync_bool_compare_and_swap(&m->owner, 0, me)) return;
    uint64_t flags = spin_lock(&lock);
    __sync_fetch_and_add(&m->waiting, 1);
    while (!__sync_bool_compare_and_swap(&m->owner, 0, me)) process_wait_on(m, &lock);
    __sync_fetch_and_sub(&m->waiting, 1);
    spin_unlock(&lock, flags);
}

void kmutex_unlock(kmutex_t* m) {
    process_t* me = thread_current();
    if (m->owner != me) panic("A kernel lock was given back by another thread");
    m->owner = 0;
    __sync_synchronize();
    if (m->waiting) {
        uint64_t flags = spin_lock(&lock);
        process_wake_all(m);
        spin_unlock(&lock, flags);
    }
    me->holds--;
}
