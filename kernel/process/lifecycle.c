/* Exit, kill, wait and reap. */
#include "process_internal.h"

void process_exit(int exit_code) {
    if (!current_process || current_process->pid == 0) return;

    /* schedule_tick() runs with interrupts already disabled (interrupt
     * gates, no sti before it) and switches away from any process whose
     * state is TERMINATED/BLOCKED/SLEEPING the instant it sees it. Setting
     * state = TERMINATED and then unblocking waiters are two separate
     * writes; if a timer tick landed between them, the scheduler would
     * switch this (now-dead) process out before the unblock loop ran, and
     * since a TERMINATED process never runs again, those waiters would
     * stay PROC_BLOCKED forever. cli/sti makes the pair atomic so the
     * timer can't observe the state in between. */

    /* A crashed program's connections are reset (SYS_EXIT has already closed
     * them properly). */
    net_release_owner(current_process->pid, 0);
    asm volatile("cli");
    current_process->state = PROC_TERMINATED;
    current_process->exit_code = exit_code;

    /* Unblock any waiting process */
    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_BLOCKED &&
            (processes[i].wait_target == 0 || processes[i].wait_target == current_process->pid)) {
            processes[i].state = PROC_READY;
            processes[i].wait_target = 0;
        }
    }

    /* Close any pipe ends this process owned now, not only once someone reaps
     * it: a process on the other end may be blocked waiting for exactly this.
     * It has to happen before sti - once preempted, a TERMINATED process
     * never runs again. */
    close_process_pipes(current_process);
    asm volatile("sti");

    /* Spin until scheduler switches us out */
    while (1) {
        asm volatile("sti; hlt");
    }
}

void process_wait(uint64_t pid) {
    process_waitpid(pid, 0, 0);
}

int process_waitpid(uint64_t pid, int* status, int options) {
    process_t* target = process_get(pid);
    if (!target || target->state == PROC_UNUSED || pid == 0) return -1;
    /* A process may only wait for (and so reap) its own children. The shell,
     * PID 0, owns the machine and may wait for anything. */
    if (current_process->pid != 0 && target->parent_pid != current_process->pid) return -1;

    if (options & 1) {
        if (target->state != PROC_TERMINATED) return 0;
    } else {
        current_process->wait_target = pid;
        current_process->state = PROC_BLOCKED;

        while (target->state != PROC_TERMINATED && target->state != PROC_UNUSED) {
            asm volatile("sti; hlt");
        }

        current_process->state = PROC_RUNNING;
        current_process->wait_target = 0;
    }

    if (target->state == PROC_UNUSED) return -1;
    if (status) *status = target->exit_code;
    int exit_code = target->exit_code;

    /* Clean up terminated process */
    process_cleanup(target);
    target->state = PROC_UNUSED;
    target->pid = 0;
    return exit_code;
}

void process_detach(uint64_t pid) {
    process_t* p = process_get(pid);
    if (p && p->pid != 0) p->detached = 1;
}

int process_reap_terminated(void) {
    int reaped = 0;
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_TERMINATED && processes[i].detached) {
            process_cleanup(&processes[i]);
            processes[i].state = PROC_UNUSED;
            processes[i].pid = 0;
            processes[i].detached = 0;
            reaped++;
        }
    }
    return reaped;
}

void process_terminate(uint64_t pid) {
    process_t* p = process_get(pid);
    if (!p || p->pid == 0) return;

    /* Same hazard as process_exit(): state must become TERMINATED and the
     * blocked-process sweep must happen as one atomic step, or a timer
     * tick landing in between can leave waiters stuck forever. */
    asm volatile("cli");
    p->state = PROC_TERMINATED;

    for (int i = 0; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_BLOCKED) {
            processes[i].state = PROC_READY;
        }
    }
    close_process_pipes(p);
    asm volatile("sti");
    net_release_owner(pid, 0);
}
