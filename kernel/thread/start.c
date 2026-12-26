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

    process_t* t = process_claim_slot(p->name, p);
    if (t) {
        t->is_user = 1;
        t->cr3 = p->cr3;
        t->parent_pid = p->pid;
        t->stack_area = stack;
        cpu_context_t* ctx = process_first_context(t, entry);
        ctx->rsp = p->areas[stack].end - 8;     /* as after a call; the entry must end with SYS_THREAD_EXIT */
        ctx->rdi = a;
        ctx->rsi = b;
    }
    int tid = -1;
    if (t) {
        uint64_t flags = spin_lock(&process_table);
        if (!p->ending) {                       /* else too late */
            p->threads++;
            p->had_threads = 1;
            tid = (int)t->pid;
            process_ready(t);
        }
        spin_unlock(&process_table, flags);
        if (tid < 0) process_free_slot(t);
    }
    if (tid < 0) {
        kmutex_lock(&p->memory);
        process_stack_free(p, stack);
        kmutex_unlock(&p->memory);
    }
    return tid;
}

int thread_join(uint64_t tid, int* code) {
    process_t* p = process_get_current();
    for (;;) {
        uint64_t flags = spin_lock(&process_table);
        process_t* t = 0;
        for (int i = 0; i < process_slots && !t; i++)
            if (process_there(&processes[i]) && processes[i].pid == tid && processes[i].program == p) t = &processes[i];
        if (!t || t == p || t == thread_current()) {
            spin_unlock(&process_table, flags);
            return -1;
        }
        if (t->state == PROC_TERMINATED && !t->on_cpu) {
            int stack = t->stack_area;
            *code = t->exit_code;
            t->state = PROC_LEAVING;
            spin_unlock(&process_table, flags);
            process_free_slot(t);
            kmutex_lock(&p->memory);
            process_stack_free(p, stack);
            kmutex_unlock(&p->memory);
            return 0;
        }
        process_wait_on(processes, &process_table);
        spin_unlock(&process_table, flags);
        if (signal_interrupted()) return -2;
    }
}
