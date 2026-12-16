/* The process table and simple queries. */
#include "process_internal.h"

process_t processes[MAX_PROCESSES];

process_t* current_process = 0;

static uint64_t foreground_pid = 0;  /* see process_set_foreground() in process.h */

void process_set_foreground(uint64_t pid) {
    foreground_pid = pid;
}

uint64_t process_foreground(void) {
    return foreground_pid;
}

int process_is_foreground(uint64_t pid) {
    return foreground_pid == pid;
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
    p->kernel_stack = 0;
    p->kernel_stack_top = (uint64_t)(uintptr_t)stack_top;
    p->kernel_rsp = 0;
    p->cr3 = vmm_get_cr3();
    p->exit_code = 0;
    p->detached = 0;
    p->wake_tick = 0;
    p->stdin_pipe = -1;
    p->stdout_pipe = -1;
    p->user_page_count = 0;

    current_process = p;

    klog_info("Process subsystem initialized");
}

process_t* process_get_current(void) {
    return current_process;
}

process_t* process_get(uint64_t pid) {
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (processes[i].state != PROC_UNUSED && processes[i].pid == pid) {
            return &processes[i];
        }
    }
    return 0;
}

int process_is_running(uint64_t pid) {
    process_t* p = process_get(pid);
    return p && (p->state == PROC_RUNNING || p->state == PROC_READY);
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
