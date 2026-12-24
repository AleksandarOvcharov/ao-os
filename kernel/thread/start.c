/* Starting a thread and waiting for its end. */
#include "../process/process_internal.h"
#include "entropy.h"
#include "thread.h"

process_t* thread_current(void) {
    uint64_t flags = arch_irq_save();       /* or it might go on on another processor in between */
    process_t* t = this_cpu()->current;
    arch_irq_restore(flags);
    return t;
}

int thread_start(uint64_t entry, uint64_t a, uint64_t b) {
    process_t* p = process_get_current();
    if (!p->is_user || entry < p->image_start || entry >= p->image_end) return -1;

    kmutex_lock(&p->memory);
    int stack = process_stack_new(p);
    kmutex_unlock(&p->memory);
    if (stack < 0) return -1;

    process_t* t = process_claim_slot(p->name);
    if (t) {
        t->program = p;
        t->is_user = 1;
        t->cr3 = p->cr3;
        t->parent_pid = p->pid;
        t->stack_area = stack;
        cpu_context_t* ctx = process_first_context(t, entry);
        ctx->rsp = p->areas[stack].end - 8;     /* as after a call; the entry must end with SYS_THREAD_EXIT */
        ctx->rdi = a;
        ctx->rsi = b;
    }
    uint64_t flags = arch_irq_save();
    if (t && p->ending) { process_free_slot(t); t = 0; }        /* too late */
    if (t) {
        p->threads++;
        p->had_threads = 1;
        process_ready(t);
    }
    int tid = t ? (int)t->pid : -1;
    arch_irq_restore(flags);
    if (!t) {
        kmutex_lock(&p->memory);
        process_stack_free(p, stack);
        kmutex_unlock(&p->memory);
    }
    return tid;
}

int thread_join(uint64_t tid, int* code) {
    process_t* p = process_get_current();
    for (;;) {
        uint64_t flags = arch_irq_save();
        process_t* t = 0;
        for (int i = 0; i < MAX_PROCESSES && !t; i++)
            if (processes[i].state != PROC_UNUSED && processes[i].pid == tid && processes[i].program == p) t = &processes[i];
        if (!t || t == p || t == thread_current()) {
            arch_irq_restore(flags);
            return -1;
        }
        if (t->state == PROC_TERMINATED && !t->on_cpu) {
            int stack = t->stack_area;
            *code = t->exit_code;
            process_free_slot(t);
            arch_irq_restore(flags);
            kmutex_lock(&p->memory);
            process_stack_free(p, stack);
            kmutex_unlock(&p->memory);
            return 0;
        }
        process_wait_on(processes);
        arch_irq_restore(flags);
        if (signal_interrupted()) return -2;
    }
}
