/* Sleeping until something happens or a time is over, and waking who does. */
#include "process_internal.h"
#include "entropy.h"
#include "thread.h"

/* How many sleep or are about to, by a part of the address: with none, process_wake() need not look through the table. */
#define PARTS 64
static volatile int sleepers[PARTS];
static volatile int* sleepers_of(const void* what) { return &sleepers[((uintptr_t)what >> 4 ^ (uintptr_t)what >> 10) % PARTS]; }

/* The caller has t's lock. One that is still leaving its processor goes into a queue when it has: schedule_done(). */
static void make_ready(process_t* t) {
    t->state = PROC_READY;
    if (!t->on_cpu) queue_add(t);
}

void process_ready(process_t* t) {
    uint64_t flags = spin_lock(&t->lock);
    make_ready(t);
    spin_unlock(&t->lock, flags);
}

/* Wakes t if it sleeps, and if not, its next sleep ends at once: a signal is not slept through. */
void process_poke(process_t* t) {
    uint64_t flags = spin_lock(&t->lock);
    t->poke = 1;
    if (t->state == PROC_BLOCKED || t->state == PROC_SLEEPING) make_ready(t);
    spin_unlock(&t->lock, flags);
}

/* The first processor's clock */
void process_wake_sleepers(void) {
    uint64_t now = timer_get_ticks();
    for (int i = 0; i < process_slots; i++) {
        process_t* t = &processes[i];
        if (!t->wake_tick || t->wake_tick > now) continue;
        uint64_t flags = spin_lock(&t->lock);
        if (t->wake_tick && t->wake_tick <= now && (t->state == PROC_SLEEPING || t->state == PROC_BLOCKED)) {
            t->wake_tick = 0;
            make_ready(t);
        }
        spin_unlock(&t->lock, flags);
    }
}

/* Goes to sleep, unless there was a signal. A thread that has locks of the kernel must go on, and hears of it later. */
static int fall_asleep(process_t* self, process_state_t how, const void* what) {
    uint64_t flags = spin_lock(&self->lock);
    int poked = self->poke && !self->holds;
    if (poked) self->poke = 0;
    else {
        self->waits_for = what;
        self->state = how;
    }
    spin_unlock(&self->lock, flags);
    return !poked;
}

void process_sleep_ticks(uint64_t ticks) {
    process_t* self = thread_current();
    if (!self || self->pid == 0 || ticks == 0) return;
    uint64_t flags = arch_irq_save();
    self->wake_tick = timer_get_ticks() + ticks;
    do {
        if (fall_asleep(self, PROC_SLEEPING, 0)) process_yield();
    } while (!signal_interrupted() && self->wake_tick);     /* a signal to act on ends it early */
    self->wake_tick = 0;
    arch_irq_restore(flags);
}

void process_sleep_urgent(const void* what, uint64_t ticks, spinlock_t* l) {
    process_t* self = thread_current();
    int before = self->urgent;
    self->urgent = 1;
    process_wait_on_for(what, ticks, l);
    self->urgent = before;
}

int process_wait_on_for(const void* what, uint64_t ticks, spinlock_t* l) {
    process_t* self = thread_current();
    volatile int* n = sleepers_of(what);
    uint64_t flags = arch_irq_save();
    __sync_fetch_and_add(n, 1);
    self->wake_tick = ticks ? timer_get_ticks() + ticks : 0;
    int sleeps = fall_asleep(self, PROC_BLOCKED, what);
    if (l) spin_unlock(l, flags);                           /* interrupts stay off */
    if (sleeps) process_yield();

    uint64_t own = spin_lock(&self->lock);
    int no_scheduler = self->state == PROC_BLOCKED;         /* not yet */
    if (no_scheduler) self->state = PROC_RUNNING;
    int over = sleeps && ticks && !self->wake_tick;
    self->waits_for = 0;
    self->wake_tick = 0;
    spin_unlock(&self->lock, own);
    if (no_scheduler) cpu_halt();
    __sync_fetch_and_sub(n, 1);
    if (l) spin_lock(l);
    arch_irq_restore(flags);
    return over ? -1 : 0;
}

void process_wait_on(const void* what, spinlock_t* l) { process_wait_on_for(what, 0, l); }

int process_wake(const void* what, int count) {
    int woken = 0;
    if (!*sleepers_of(what)) return 0;
    for (int i = 0; i < process_slots && woken < count; i++) {
        process_t* t = &processes[i];
        if (t->waits_for != what) continue;
        uint64_t flags = spin_lock(&t->lock);
        if (t->waits_for == what && t->state == PROC_BLOCKED) {
            t->waits_for = 0;                   /* it counts once, also if it does not run before the next call */
            make_ready(t);
            woken++;
        }
        spin_unlock(&t->lock, flags);
    }
    return woken;
}

void process_wake_all(const void* what) { process_wake(what, MAX_PROCESSES); }
