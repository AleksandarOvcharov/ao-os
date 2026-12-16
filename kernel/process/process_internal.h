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

/* Scheduling */
#define TIME_QUANTUM 5  /* 50ms at 100Hz */

extern char stack_top[];  /* From boot.asm */

extern process_t processes[MAX_PROCESSES];
extern process_t* current_process;
process_t* process_get(uint64_t pid);
void close_process_pipes(process_t* p);
void process_cleanup(process_t* p);
int process_map_user_page(process_t* p, uint64_t virt, uint64_t flags);

#endif
