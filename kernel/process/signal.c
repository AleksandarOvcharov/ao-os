/* Signals: posting, delivery to user handlers and the way back. */
#include "process_internal.h"
#include "entropy.h"
#include "thread.h"
#include "usercopy.h"

#define BIT(sig)    (1u << (sig))
#define USER_FLAGS  0xCD5ULL        /* the status flags and DF, nothing else */

static int user_code(uint64_t a) { return a >= current_process->image_start && a < current_process->image_end; }

/* Whether a context fits on the stack there. */
static int user_frame(uint64_t a) {
    const area_t* stack = &current_process->areas[AREA_STACK];
    return a >= stack->start && a <= stack->end - sizeof(cpu_context_t);
}

void signal_post(process_t* p, int sig) {
    if (!p || p->pid == 0 || sig <= 0 || sig >= SIG_MAX) return;
    p = p->program;
    uint64_t handler = sig == SIGKILL ? SIG_DFL : p->sig_handler[sig];
    if (p->state == PROC_TERMINATED || handler == SIG_IGN || (handler == SIG_DFL && sig == SIGCHLD)) return;
    p->sig_pending |= BIT(sig);
    /* The first thread runs the handlers; the others wake only for what ends the program. */
    for (int i = 1; i < process_slots; i++)
        if (processes[i].program == p && (&processes[i] == p || handler == SIG_DFL)) process_poke(&processes[i]);
}

int signal_send(uint64_t pid, int sig) {
    uint64_t fl = spin_lock(&process_table);
    process_t* p = process_get(pid);
    signal_post(p, sig);
    spin_unlock(&process_table, fl);
    return p && pid ? 0 : -1;
}

int signal_interrupt_foreground(void) {
    return signal_send(process_foreground(), SIGINT) == 0;
}

/* The pending signal to act on: any fatal one first, else one with a handler
 * unless a handler is already running. 0 = none. take: it is not pending any more, its handler runs now. */
static int next_signal(process_t* p, int* fatal, int take) {
    int caught = 0;
    uint64_t fl = spin_lock(&process_table);
    *fatal = 0;
    for (int s = 1; s < SIG_MAX; s++) {
        if (!(p->sig_pending & BIT(s))) continue;
        if (s == SIGKILL || p->sig_handler[s] == SIG_DFL) { *fatal = 1; caught = s; break; }
        if (!caught && !p->in_signal) caught = s;
    }
    if (take && caught && !*fatal) {
        p->sig_pending &= ~BIT(caught);
        p->in_signal = 1;
    }
    spin_unlock(&process_table, fl);
    return caught;
}

int signal_ending(void) {
    process_t* p = current_process;
    if (!p || p->pid == 0) return 0;
    int fatal = 0;
    if (p->sig_pending) next_signal(p, &fatal, 0);
    return fatal || p->ending;
}

int signal_interrupted(void) {
    process_t *t = thread_current(), *p = t ? t->program : 0;
    if (!p || p->pid == 0 || t->holds) return 0;        /* with a lock of the kernel it must go on */
    if (p->ending) process_exit(p->exit_code);
    if (!p->sig_pending) return 0;
    int fatal, s = next_signal(p, &fatal, 0);
    if (fatal) process_exit(128 + s);
    return t == p && s != 0;
}

int signal_deliver(cpu_context_t* ctx) {
    process_t* p = current_process;
    if (!p || (ctx->cs & 3) != 3) return 0;
    if (p->ending) return SIGKILL;
    if (!p->sig_pending) return 0;
    int first = thread_current() == p, fatal, s = next_signal(p, &fatal, first);
    if (fatal) return s;
    if (!s || !first) return 0;

    /* Save the interrupted context on the user stack, 16-byte aligned, with
     * the restorer as the handler's return address below it. */
    uint64_t frame = (ctx->rsp - sizeof(cpu_context_t)) & ~15ULL;
    if (!user_frame(frame) || !user_frame(frame - 8) || copy_to_user(frame, ctx, sizeof *ctx) != 0 ||
        copy_to_user(frame - 8, &p->sig_restorer, sizeof p->sig_restorer) != 0) return s;       /* no stack left */
    ctx->rsp = frame - 8;
    ctx->rip = p->sig_handler[s];
    ctx->rdi = (uint64_t)s;
    ctx->rflags &= ~0x400ULL;                   /* the ABI wants DF clear */
    return 0;
}

int signal_return(cpu_context_t* ctx) {
    process_t* p = current_process;
    cpu_context_t saved;
    if (thread_current() != p || !p->in_signal || !user_frame(ctx->rsp) || copy_from_user(&saved, ctx->rsp, sizeof saved) != 0) return -1;
    /* A non-canonical rip would fault inside the kernel's iretq. */
    if (saved.rip >= 0x0000800000000000ULL) return -1;
    saved.cs = SEL_USER_CS;
    saved.ss = SEL_USER_DS;
    saved.rflags = (saved.rflags & USER_FLAGS) | 0x202;
    *ctx = saved;
    p->in_signal = 0;
    return 0;
}

int signal_set_handler(int sig, uint64_t handler, uint64_t restorer) {
    process_t* p = current_process;
    if (sig <= 0 || sig >= SIG_MAX || sig == SIGKILL) return -1;
    if (handler != SIG_DFL && handler != SIG_IGN) {
        if (!user_code(handler) || !user_code(restorer)) return -1;
        p->sig_restorer = restorer;
    }
    uint64_t fl = spin_lock(&process_table);
    p->sig_handler[sig] = handler;
    if (handler == SIG_IGN) p->sig_pending &= ~BIT(sig);
    spin_unlock(&process_table, fl);
    return 0;
}
