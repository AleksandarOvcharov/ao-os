/* Exit, kill, wait and reap: the parent/child life of a process. */
#include "process_internal.h"
#include "entropy.h"
#include "aode.h"

void process_die(process_t* p, int exit_code) {
    if (p->state == PROC_UNUSED || p->state == PROC_TERMINATED) return;
    p->state = PROC_TERMINATED;
    p->exit_code = exit_code;
    p->sig_pending = 0;
    aode_process_gone(p->pid);

    /* Orphans go to the kernel, which reaps them without being asked. */
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state != PROC_UNUSED && processes[i].parent_pid == p->pid) {
            processes[i].parent_pid = 0;
            processes[i].detached = 1;
        }
    }
    if (p->parent_pid) signal_post(process_get(p->parent_pid), SIGCHLD);

    /* Everyone blocked in waitpid looks again and blocks again if need be. */
    for (int i = 0; i < MAX_PROCESSES; i++)
        if (processes[i].state == PROC_BLOCKED) processes[i].state = PROC_READY;

    /* Close any pipe ends now, not only once someone reaps it: a process on
     * the other end may be blocked waiting for exactly this. */
    close_process_pipes(p);
}

void process_exit(int exit_code) {
    if (!current_process || current_process->pid == 0) return;

    /* A crashed program's connections are reset (SYS_EXIT has already closed
     * them properly). */
    net_release_owner(current_process->pid, 0);

    /* One atomic step: a timer tick in the middle would switch this dead
     * process out before its waiters were woken. */
    asm volatile("cli");
    process_die(current_process, exit_code);

    /* Spin until scheduler switches us out */
    while (1) {
        asm volatile("sti; hlt");
    }
}

void process_wait(uint64_t pid) {
    process_waitpid(pid, 0, 0);
}

static void release_slot(process_t* p) {
    process_cleanup(p);
    p->state = PROC_UNUSED;
    p->pid = 0;
    p->detached = 0;
}

int process_waitpid(uint64_t pid, int* status, int options) {
    process_t* self = current_process;
    int any = pid == (uint64_t)-1;
    if (!any && pid == 0) return -1;
    /* A foreground program hands the keyboard (and Ctrl+C) to the child it
     * waits for. */
    int lend = !any && self->pid && process_is_foreground(self->pid);
    int result;

    for (;;) {
        uint64_t fl = arch_irq_save();
        process_t* dead = 0;
        int children = 0;
        for (int i = 1; i < MAX_PROCESSES && !dead; i++) {
            process_t* c = &processes[i];
            if (c->state == PROC_UNUSED || (!any && c->pid != pid)) continue;
            /* A process may only wait for (and so reap) its own children. The
             * shell, PID 0, owns the machine and may wait for anything. */
            if ((any || self->pid) && c->parent_pid != self->pid) continue;
            children = 1;
            if (c->state == PROC_TERMINATED) dead = c;
        }
        if (dead || !children || (options & 1)) {
            result = dead ? (int)dead->pid : (children ? 0 : -1);
            if (dead) {
                if (status) *status = dead->exit_code;
                release_slot(dead);
            }
            arch_irq_restore(fl);
            break;
        }
        if (lend) process_set_foreground(pid);
        self->state = PROC_BLOCKED;
        asm volatile("sti; hlt");
        arch_irq_restore(fl);
        /* A caught signal ends the wait; SIGCHLD is what we are waiting for. */
        if (signal_interrupted() && (self->sig_pending & ~(1u << SIGCHLD))) { result = -1; break; }
    }

    if (lend) process_set_foreground(self->pid);
    self->state = PROC_RUNNING;
    return result;
}

void process_detach(uint64_t pid) {
    process_t* p = process_get(pid);
    if (p && p->pid != 0) p->detached = 1;
}

int process_reap_terminated(void) {
    int reaped = 0;
    for (int i = 1; i < MAX_PROCESSES; i++) {
        uint64_t fl = arch_irq_save();          /* the shell and the desktop both reap */
        if (processes[i].state == PROC_TERMINATED && processes[i].detached && &processes[i] != current_process) {
            release_slot(&processes[i]);
            reaped++;
        }
        arch_irq_restore(fl);
    }
    return reaped;
}

void process_terminate(uint64_t pid) {
    process_t* p = process_get(pid);
    if (!p || p->pid == 0) return;

    uint64_t fl = arch_irq_save();
    process_die(p, 128 + SIGKILL);
    arch_irq_restore(fl);
    net_release_owner(pid, 0);
}
