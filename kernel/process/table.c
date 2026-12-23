/* The process table and simple queries. */
#include "process_internal.h"
#include "entropy.h"
#include "terminal.h"

process_t processes[MAX_PROCESSES];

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
    for (int i = 0; i < MAX_PROCESSES; i++) {
        processes[i].state = PROC_UNUSED;
        processes[i].pid = 0;
    }

    /* Create kernel process (PID 0) - represents current execution */
    process_t* p = &processes[0];
    p->pid = 0;
    p->state = PROC_RUNNING;
    strcpy(p->name, "kernel");
    p->is_user = 0;
    p->term = 0;
    strcpy(p->cwd, "/");
    p->kernel_stack = (uint8_t*)stack_bottom;
    *(uint64_t*)(uintptr_t)p->kernel_stack = STACK_GUARD;
    p->kernel_stack_top = (uint64_t)(uintptr_t)stack_top;
    p->kernel_rsp = 0;
    p->cr3 = vmm_get_cr3();
    p->exit_code = 0;
    p->detached = 0;
    p->wake_tick = 0;
    p->stdin_pipe = -1;
    p->stdout_pipe = -1;
    p->user_page_count = 0;

    p->on_cpu = 1;
    cpus[0].current = p;
    static uint8_t idle_stack[PROCESS_KERNEL_STACK_SIZE] __attribute__((aligned(16)));
    process_init_idle(&cpus[0], idle_stack);

    klog_info("Process subsystem initialized");
}

process_t* process_get_current(void) {
    uint64_t flags = arch_irq_save();       /* or it might go on on another processor in between */
    process_t* p = this_cpu()->current;
    arch_irq_restore(flags);
    return p;
}

process_t* process_get(uint64_t pid) {
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (processes[i].state != PROC_UNUSED && processes[i].pid == pid) {
            return &processes[i];
        }
    }
    return 0;
}

int process_list(process_t** list) {
    *list = processes;
    return MAX_PROCESSES;
}

const char* process_state_name(process_state_t s) {
    switch (s) {
        case PROC_LOADING: return "LOADING";
        case PROC_READY: return "READY";
        case PROC_RUNNING: return "RUNNING";
        case PROC_BLOCKED: return "BLOCKED";
        case PROC_SLEEPING: return "SLEEPING";
        case PROC_TERMINATED: return "TERMINATED";
        default: return "UNUSED";
    }
}
