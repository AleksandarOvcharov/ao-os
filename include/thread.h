#ifndef THREAD_H
#define THREAD_H

/* Threads of a program (kernel/thread/). Each has a slot of the process table, with a kernel stack and a
 * state of its own. All else - memory, handles, folder, rights, signals - is in the slot of the program,
 * process_t.program, which is that of its first thread and stays until the last one has ended. */

#include "process.h"

/* process_get_current() is the program that runs here; this is the thread. */
process_t* thread_current(void);

/* Starts entry(a, b) in the current program: the thread's number, or -1. */
int thread_start(uint64_t entry, uint64_t a, uint64_t b);
/* Waits for a thread of the current program and gives its slot back: 0, -1 if there is none, -2 when a
 * signal's handler wants to run first. */
int thread_join(uint64_t tid, int* code);
void thread_exit(int code) __attribute__((noreturn));   /* the last one ends the program */

/* t, which runs here or never will, is over; with it, or as soon as each notices, all of its program.
 * Call with interrupts off and then leave: it runs no further once switched. */
void thread_end_program(process_t* t, int code);
void thread_over(process_t* t, int code);               /* only this one */
int thread_siblings(const process_t* p);                /* 1 if a thread of p, dead or alive, is still on a processor */

/* Waiting for a word of memory to change, for locks in programs. ticks 0: for ever.
 * 0 woken (or for no reason: look again), 1 it was not value, -1 no such memory, -2 the time is over. */
int thread_wait_word(uint64_t addr, uint32_t value, uint64_t ticks);
int thread_wake_word(uint64_t addr, int count);         /* how many it woke */

#endif
