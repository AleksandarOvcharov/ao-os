/* The end of a thread, and of a program with several: each thread leaves by itself, on its way back to the
 * program or where it waits, so none is stopped in the middle of the filesystem. The last one closes up. */
#include "../process/process_internal.h"
#include "aode.h"
#include "thread.h"

/* With the table locked: the program p is a zombie now, until somebody asks for its exit code. */
static void die(process_t* p) {
    p->state = PROC_TERMINATED;
    p->sig_pending = 0;
    p->ending = 1;

    /* Orphans go to the kernel, which reaps them without being asked. */
    for (int i = 1; i < process_slots; i++) {
        if (process_there(&processes[i]) && processes[i].parent_pid == p->pid && processes[i].program == &processes[i]) {
            processes[i].parent_pid = 0;
            processes[i].detached = 1;
        }
    }
    if (p->parent_pid) signal_post(process_get(p->parent_pid), SIGCHLD);
}

/* With the table locked: waitpid() and thread_join() look again. */
static void over(process_t* t, int code) {
    t->state = t == t->program ? PROC_FINISHED : PROC_TERMINATED;       /* the first one's slot is the program's */
    if (t != t->program) t->exit_code = code;
    process_wake_all(processes);
}

/* The thread that runs here is over; whole: and its program. */
static void end(int code, int whole) {
    process_t *t = thread_current(), *p = t->program;
    uint64_t flags = spin_lock(&process_table);
    if (whole && !p->ending) {
        p->ending = 1;
        p->exit_code = code;
        for (int i = 0; i < process_slots; i++) if (processes[i].program == p && &processes[i] != t) process_poke(&processes[i]);
    }
    if (t == p && !p->ending) p->exit_code = code;
    int last = --p->threads == 0;
    if (!last) over(t, code);               /* at once: the last one, on another processor, says that all of it is dead */
    spin_unlock(&process_table, flags);
    if (!last) return;

    /* Its handles are closed now, not only once someone reaps it: a process on
     * the other end of a pipe may be blocked waiting for exactly this. */
    aode_process_gone(p->pid);
    handle_close_all(p);
    process_drop_shared(p);

    flags = spin_lock(&process_table);
    over(t, code);
    die(p);
    spin_unlock(&process_table, flags);
}

void thread_end_program(int code) { end(code, 1); }

void thread_exit(int code) {
    process_t* t = thread_current();
    if (t->program->threads == 1) net_release_owner(t->program->pid, 1);
    asm volatile("cli");
    end(code, 0);
    for (;;) process_yield();           /* the first one does not return */
}
