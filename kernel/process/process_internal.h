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
extern int process_slots;            /* no slot from this one on was ever used: nobody has to look there */
#define current_process process_get_current()
process_t* process_get(uint64_t pid);
process_t* process_claim_slot(const char* name);     /* LOADING, with an empty kernel stack and nothing else; or 0 */
void process_free_slot(process_t* p);                /* no processor may be on its stack any more */
cpu_context_t* process_first_context(process_t* p, uint64_t entry);     /* what it starts with */
void process_cleanup(process_t* p);
void process_init_stacks(void);
void process_ready(process_t* p);    /* it may run: at once, if a processor has nothing to do */
/* Turns the program p into a zombie: orphans its children, tells its parent. Call with interrupts off;
 * it runs no further once switched. One that has run ends by thread_end_program() (thread.h), which comes here. */
uint64_t process_forget_page(process_t* p, uint64_t virt);      /* the page it was, or 0; it is not given back */
void process_die(process_t* p, int exit_code);
int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags);

#endif
