/* The end of a thread, and of a program with several: each thread leaves by itself, on its way back to the
 * program or where it waits, so none is stopped in the middle of the filesystem. The last one closes up. */
#include "../process/process_internal.h"
#include "thread.h"

void thread_over(process_t* t, int code) {
    process_t* p = t->program;
    if (t->state == PROC_UNUSED || t->state == PROC_TERMINATED || t->state == PROC_FINISHED) return;
    p->threads--;
    if (t == p) {
        t->state = PROC_FINISHED;       /* its slot is the program's */
        if (!p->ending) p->exit_code = code;
    } else {
        t->state = PROC_TERMINATED;
        t->exit_code = code;
        process_wake_all(processes);    /* thread_join() looks again */
    }
    if (p->threads == 0) process_die(p, p->exit_code);
}

void thread_end_program(process_t* t, int code) {
    process_t* p = t->program;
    if (!p->ending) {
        p->ending = 1;
        p->exit_code = code;
        for (int i = 0; i < MAX_PROCESSES; i++)
            if (processes[i].program == p && &processes[i] != t &&
                (processes[i].state == PROC_BLOCKED || processes[i].state == PROC_SLEEPING)) process_ready(&processes[i]);
    }
    thread_over(t, code);
}

void thread_exit(int code) {
    process_t* t = thread_current();
    if (t->program->threads == 1) net_release_owner(t->program->pid, 1);
    asm volatile("cli");
    thread_over(t, code);
    for (;;) process_yield();           /* the first one does not return */
}

int thread_siblings(const process_t* p) {
    for (int i = 0; i < MAX_PROCESSES; i++)
        if (processes[i].program == p && processes[i].state != PROC_UNUSED && processes[i].on_cpu) return 1;
    return 0;
}
