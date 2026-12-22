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
#include "pipe.h"
#include "net.h"
#include "ksignal.h"

/* Scheduling */
#define TIME_QUANTUM 5  /* 50ms at 100Hz */

extern char stack_bottom[], stack_top[];  /* From boot.asm */

/* At the lowest address of every kernel stack. The scheduler looks whether it is still there. */
#define STACK_GUARD 0x57AC6B0770AD0BADull

extern process_t processes[MAX_PROCESSES];
extern process_t* current_process;
process_t* process_get(uint64_t pid);
void close_process_pipes(process_t* p);
void process_cleanup(process_t* p);
/* Turns p into a zombie: orphans its children, tells its parent. Call with
 * interrupts off; a process that dies this way runs no further once switched. */
void process_die(process_t* p, int exit_code);
int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags);

#endif
