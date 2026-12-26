/* Exit, wait and reap: the parent/child life of a process. The end of a thread is in kernel/thread/end.c. */
#include "process_internal.h"
#include "entropy.h"
#include "aode.h"
#include "thread.h"

void process_exit(int exit_code) {
    process_t* t = thread_current();
    if (!t || t->pid == 0) return;

    /* A crashed program's connections are reset (SYS_EXIT has already closed
     * them properly). While other threads may use them, they stay: see process_cleanup(). */
    if (t->program->threads == 1) net_release_owner(t->program->pid, 0);

    asm volatile("cli");                /* once it says that it is over, it must not be switched out before the yield */
    thread_end_program(exit_code);
    for (;;) process_yield();           /* the first one does not return */
}

/* The processor has left t's stack, for good. */
void process_left(process_t* t) {
    uint64_t flags = spin_lock(&process_table);
    t->on_cpu = 0;
    process_wake_all(processes);        /* now it can be reaped */
    spin_unlock(&process_table, flags);
}

void process_wait(uint64_t pid) {
    process_waitpid(pid, 0, 0);
}

/* Dead, and no processor is still leaving one of its threads. With the table locked, as the next two. */
static int can_go(const process_t* p) {
    if (p->state != PROC_TERMINATED || p->program != p) return 0;
    for (int i = 0; i < process_slots; i++) if (processes[i].program == p && processes[i].on_cpu) return 0;
    return 1;
}

/* The program and the threads that nobody waited for are for the caller alone from here on. */
static void claim(process_t* p) {
    for (int i = 1; i < process_slots; i++) if (processes[i].program == p && processes[i].state != PROC_LEAVING) processes[i].state = PROC_LEAVING;
}

static void release(process_t* p) {
    process_cleanup(p);
    for (int i = 1; i < process_slots; i++)
        if (processes[i].program == p && &processes[i] != p) process_free_slot(&processes[i]);
    process_free_slot(p);               /* the last: the others point to it */
}

void process_discard(process_t* p) {
    uint64_t flags = spin_lock(&process_table);
    p->state = PROC_LEAVING;
    spin_unlock(&process_table, flags);
    release(p);
}

int process_waitpid(uint64_t pid, int* status, int options) {
    process_t* self = current_process;
    int any = pid == (uint64_t)-1;
    if (!any && pid == 0) return -1;
    /* A foreground program hands the keyboard (and Ctrl+C) to the child it
     * waits for. */
    common_lock();                      /* the terminal's */
    int lend = !any && !(options & 1) && self->pid && process_is_foreground(self->pid);
    if (lend) process_set_foreground(pid);
    common_unlock();
    int result;

    for (;;) {
        uint64_t fl = spin_lock(&process_table);
        process_t* dead = 0;
        int children = 0;
        for (int i = 1; i < process_slots && !dead; i++) {
            process_t* c = &processes[i];
            if (!process_there(c) || c->program != c || (!any && c->pid != pid)) continue;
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
                claim(dead);
            }
            spin_unlock(&process_table, fl);
            if (dead) release(dead);
            break;
        }
        process_wait_on(processes, &process_table);
        spin_unlock(&process_table, fl);
        /* A caught signal ends the wait; SIGCHLD is what we are waiting for. */
        if (signal_interrupted() && (self->sig_pending & ~(1u << SIGCHLD))) { result = -1; break; }
    }

    if (lend) {
        common_lock();
        process_set_foreground(self->pid);
        common_unlock();
    }
    return result;
}

void process_detach(uint64_t pid) {
    uint64_t flags = spin_lock(&process_table);
    process_t* p = process_get(pid);
    if (p && p->pid != 0) p->detached = 1;
    spin_unlock(&process_table, flags);
}

int process_reap_terminated(void) {
    int reaped = 0;
    for (int i = 1; i < process_slots; i++) {
        process_t* p = &processes[i];
        if (!p->detached) continue;
        uint64_t fl = spin_lock(&process_table);
        int gone = p->detached && can_go(p);
        if (gone) claim(p);
        spin_unlock(&process_table, fl);
        if (!gone) continue;
        release(p);
        reaped++;
    }
    return reaped;
}
