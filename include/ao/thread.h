#ifndef AO_THREAD_H
#define AO_THREAD_H

/* Threads: up to 8 besides the first one, at the same time on several processors. They share everything but
 * their stacks, of 256 KB each. ao_exit(), a fault or a signal ends all of them; signal handlers run in the
 * first thread. */

#include "ao/base.h"

typedef int (*ao_thread_t)(void* arg);

__attribute__((noreturn)) static inline void ao_thread_exit(int code) {
    for (;;) syscall(SYS_THREAD_EXIT, (uint64_t)code, 0, 0);
}

/* Where a thread begins. */
__attribute__((noreturn, unused)) static void ao_thread_begin(ao_thread_t run, void* arg) { ao_thread_exit(run(arg)); }

/* Runs run(arg) in a new thread: its number, or -1. Its slot is free again after ao_thread_join(). */
static inline int ao_thread_start(ao_thread_t run, void* arg) {
    return syscall(SYS_THREAD_START, (uintptr_t)ao_thread_begin, (uintptr_t)run, (uintptr_t)arg);
}

/* Waits until it has ended: 0 and what run returned, or -1 if there is no such thread. */
static inline int ao_thread_join(int thread, int* code) {
    int r;
    while ((r = syscall(SYS_THREAD_JOIN, (uint64_t)thread, (uintptr_t)code, 0)) == -2) { }    /* a signal */
    return r;
}

/* Sleeps while *word is value, until ao_wake() or for so many ticks (0: any time). It may also return without
 * a reason, so look again. -2: the time is over. */
static inline int ao_wait(volatile uint32_t* word, uint32_t value, uint64_t ticks) {
    return syscall(SYS_WAIT_WORD, (uintptr_t)word, value, ticks);
}

static inline int ao_wake(volatile uint32_t* word, int count) {
    return syscall(SYS_WAKE_WORD, (uintptr_t)word, (uint64_t)count, 0);
}

/* A lock; all zero is a free one. 1: taken, 2: taken, and others may be waiting. */
typedef struct { volatile uint32_t state; } ao_mutex_t;

static inline void ao_lock(ao_mutex_t* m) {
    if (__sync_bool_compare_and_swap(&m->state, 0, 1)) return;
    while (__sync_lock_test_and_set(&m->state, 2) != 0) ao_wait(&m->state, 2, 0);
}

static inline void ao_unlock(ao_mutex_t* m) {
    if (__sync_fetch_and_and(&m->state, 0) == 2) ao_wake(&m->state, 1);
}

/* For threads that wait until something is so: hold the mutex, and while it is not so, ao_condition_wait().
 * Who changes it calls ao_condition_wake() afterwards. */
typedef struct { volatile uint32_t changes; } ao_condition_t;

static inline void ao_condition_wait(ao_condition_t* c, ao_mutex_t* m) {
    uint32_t seen = c->changes;
    ao_unlock(m);
    ao_wait(&c->changes, seen, 0);
    ao_lock(m);
}

static inline void ao_condition_wake(ao_condition_t* c, int count) {
    __sync_fetch_and_add(&c->changes, 1);
    ao_wake(&c->changes, count);
}

#endif
