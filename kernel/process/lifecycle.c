/* Exit, kill, wait and reap: the parent/child life of a process. */
#include "process_internal.h"
#include "entropy.h"
#include "aode.h"
#include "thread.h"

void process_die(process_t* p, int exit_code) {
    if (p->state == PROC_UNUSED || p->state == PROC_TERMINATED) return;
    p->state = PROC_TERMINATED;
    p->exit_code = exit_code;
    p->sig_pending = 0;
    p->ending = 1;
    p->threads = 0;
    aode_process_gone(p->pid);

    /* Orphans go to the kernel, which reaps them without being asked. */
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state != PROC_UNUSED && processes[i].parent_pid == p->pid && processes[i].program == &processes[i]) {
            processes[i].parent_pid = 0;
            processes[i].detached = 1;
        }
    }
    if (p->parent_pid) signal_post(process_get(p->parent_pid), SIGCHLD);

    process_wake_all(processes);        /* waitpid() looks again */

    /* Close its handles now, not only once someone reaps it: a process on
     * the other end of a pipe may be blocked waiting for exactly this. */
    handle_close_all(p);
    process_drop_shared(p);
}

void process_exit(int exit_code) {
    process_t* t = thread_current();
    if (!t || t->pid == 0) return;

    /* A crashed program's connections are reset (SYS_EXIT has already closed
     * them properly). While other threads may use them, they stay: see process_cleanup(). */
    if (t->program->threads == 1) net_release_owner(t->program->pid, 0);

    /* One atomic step: a timer tick in the middle would switch this dead
     * process out before its waiters were woken. */
    asm volatile("cli");
    thread_end_program(t, exit_code);

    for (;;) process_yield();           /* the first one does not return */
}

void process_wait(uint64_t pid) {
    process_waitpid(pid, 0, 0);
}

/* Dead, and no processor is still leaving one of its threads. */
static int can_go(const process_t* p) {
    return p->state == PROC_TERMINATED && p->program == p && !thread_siblings(p);
}

static void release_slot(process_t* p) {
    process_cleanup(p);
    for (int i = 1; i < MAX_PROCESSES; i++)         /* the threads that nobody waited for, and itself */
        if (processes[i].state != PROC_UNUSED && processes[i].program == p) process_free_slot(&processes[i]);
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
            if (c->state == PROC_UNUSED || c->program != c || (!any && c->pid != pid)) continue;
            /* A process may only wait for (and so reap) its own children. The
             * shell, PID 0, owns the machine and may wait for anything. */
            if ((any || self->pid) && c->parent_pid != self->pid) continue;
            children = 1;
            if (can_go(c)) dead = c;    /* else its processor wakes us as it leaves */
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
        process_wait_on(processes);
        arch_irq_restore(fl);
        /* A caught signal ends the wait; SIGCHLD is what we are waiting for. */
        if (signal_interrupted() && (self->sig_pending & ~(1u << SIGCHLD))) { result = -1; break; }
    }

    if (lend) process_set_foreground(self->pid);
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
        if (processes[i].detached && can_go(&processes[i])) {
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
