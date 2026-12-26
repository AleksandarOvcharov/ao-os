#ifndef PROCESS_INTERNAL_H
#define PROCESS_INTERNAL_H

/* Private to kernel/process/. */

#include "process.h"
#include "pmm.h"
#include "vmm.h"
#include "gdt.h"
#include "string.h"
#include "klog.h"
#include "timer.h"
#include "syscall.h"
#include "net.h"
#include "ksignal.h"
#include "smp.h"

/* Scheduling */
#define TIME_QUANTUM 5  /* 50ms at 100Hz */

extern char stack_guard[], stack_bottom[], stack_top[];  /* From boot.asm */

extern process_t* processes;
extern volatile int process_slots;            /* no slot from this one on was ever used: nobody has to look there */
#define current_process process_get_current()
extern spinlock_t process_table;     /* for the slots, whose child each is, its threads, how it ended, and its signals */
process_t* process_claim_slot(const char* name, process_t* program);     /* LOADING, with an empty kernel stack and nothing else; program 0: a new one. Or 0 */
void process_free_slot(process_t* p);                /* no processor may be on its stack any more, nor anybody look at it: LOADING or LEAVING */
cpu_context_t* process_first_context(process_t* p, uint64_t entry);     /* what it starts with */
void process_cleanup(process_t* p);
void process_init_stacks(void);
uint64_t process_forget_page(process_t* p, uint64_t virt);      /* the page it was, or 0; it is not given back */
int process_map_zeros(process_t* p, uint64_t virt, uint64_t flags);     /* with p->space: a new page, unless there is one. 0 or -1 */

/* queue.c, sleep.c */
process_t* queue_next(void);
void queue_add(process_t* t);
void process_ready(process_t* t);    /* it may run: at once, if a processor has nothing to do */
void process_poke(process_t* t);
void process_wake_sleepers(void);

void process_left(process_t* t);     /* lifecycle.c: t is over and off its processor */
int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags);

#endif
