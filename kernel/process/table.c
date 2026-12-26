/* The process table and simple queries. */
#include "process_internal.h"
#include "entropy.h"
#include "fs.h"
#include "panic.h"
#include "terminal.h"

process_t* processes;
int process_slots;              /* 0: the clock already runs, but there is no table yet */

void process_set_foreground(uint64_t pid) {
    terminal_current()->foreground = pid;
}

uint64_t process_foreground(void) {
    return terminal_current()->foreground;
}

int process_is_foreground(uint64_t pid) {
    return process_foreground() == pid;
}

void process_init(void) {
    /* Not a variable: the kernel's have little room (BOOT_BSS_END). There is always memory for it this early. */
    uint64_t size = MAX_PROCESSES * sizeof(process_t);
    processes = (process_t*)(uintptr_t)pmm_alloc_pages((size + PAGE_SIZE - 1) / PAGE_SIZE);
    if (!processes) panic("No memory for the processes");
    memset(processes, 0, size);
    process_slots = 1;

    /* Create kernel process (PID 0) - represents current execution */
    process_t* p = &processes[0];
    p->pid = 0;
    p->state = PROC_RUNNING;
    strcpy(p->name, "kernel");
    p->is_user = 0;
    p->term = 0;
    strcpy(p->cwd, "/");
    strcpy(p->home, FS_HOME);
    p->kernel_stack = (uint8_t*)stack_bottom;
    vmm_guard_page(stack_guard);
    p->kernel_stack_top = (uint64_t)(uintptr_t)stack_top;
    p->kernel_rsp = 0;
    p->cr3 = vmm_get_cr3();
    p->program = p;
    p->threads = 1;
    for (int i = 0; i < HANDLES_STD; i++) p->handles[i].kind = HANDLE_TERMINAL;

    p->on_cpu = 1;
    cpus[0].current = p;
    static uint8_t idle_stack[PAGE_SIZE + PROCESS_KERNEL_STACK_SIZE] __attribute__((aligned(PAGE_SIZE)));
    process_init_idle(&cpus[0], idle_stack);
    process_init_stacks();

    klog_info("Process subsystem initialized");
}

process_t* process_get_current(void) {
    uint64_t flags = arch_irq_save();       /* or it might go on on another processor in between */
    process_t* t = this_cpu()->current;
    arch_irq_restore(flags);
    return t ? t->program : 0;
}

int process_may_end(const process_t* p) {
    uint32_t user = process_get_current()->user;
    return user == 0 || p->user == user;
}

process_t* process_get(uint64_t pid) {
    for (int i = 0; i < process_slots; i++) {
        if (processes[i].state != PROC_UNUSED && processes[i].pid == pid && processes[i].program == &processes[i]) {
            return &processes[i];
        }
    }
    return 0;
}

int process_list(process_t** list) {
    *list = processes;
    return process_slots;
}

const char* process_state_name(process_state_t s) {
    switch (s) {
        case PROC_LOADING: return "LOADING";
        case PROC_READY: return "READY";
        case PROC_RUNNING: return "RUNNING";
        case PROC_BLOCKED: return "BLOCKED";
        case PROC_SLEEPING: return "SLEEPING";
        case PROC_TERMINATED: return "TERMINATED";
        case PROC_FINISHED: return "FINISHED";
        default: return "UNUSED";
    }
}
