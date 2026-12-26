#ifndef KSIGNAL_H
#define KSIGNAL_H

/* Signals of user processes (kernel/process/signal.c). The numbers and the two
 * special handler values must match include/ao.h. */

#include "process.h"

#define SIG_MAX      32
#define SIGINT       2
#define SIGKILL      9      /* cannot be caught or ignored */
#define SIGUSR1      10
#define SIGUSR2      12
#define SIGTERM      15
#define SIGCHLD      17     /* ignored unless caught */

#define SIG_DFL      0      /* ends the process, except SIGCHLD */
#define SIG_IGN      1

/* Marks sig pending and wakes the program. Safe from an interrupt handler: the process
 * acts on it itself, on its way back to user mode or in a waiting loop. -1: there is none. */
int signal_send(uint64_t pid, int sig);
void signal_post(process_t* p, int sig);    /* the same, with the table of processes locked (process.h) */
/* Ctrl+C: SIGINT to the foreground process. 0 = there is none. */
int signal_interrupt_foreground(void);
/* For loops that wait inside the kernel. Ends the process when a fatal signal
 * is pending and this thread has no lock of the kernel; otherwise 1 when a
 * handler is waiting to run. */
int signal_interrupted(void);
/* For those that must clean up first: 1 if the program is to end. Return then, all the way. */
int signal_ending(void);
/* ctx is about to return to ring 3: redirects it into a pending handler.
 * Returns the signal that must end the process instead, or 0. */
int signal_deliver(cpu_context_t* ctx);
/* SYS_SIGRETURN: back to what the handler interrupted. -1 = bad frame. */
int signal_return(cpu_context_t* ctx);
int signal_set_handler(int sig, uint64_t handler, uint64_t restorer);

#endif
