/* What a processor does when there is nothing to do: each has an idle process of its own. */
#include "process_internal.h"

void process_idle_main(void) {
    asm volatile("cli");                /* nothing may get ready between looking and halting */
    for (;;) {
        process_yield();
        cpu_clock(0);                   /* queue_add() wakes it */
        cpu_halt();
        cpu_clock(1);
    }
}

void process_init_idle(cpu_t* cpu, uint8_t* memory) {
    process_t* p = &cpu->idle;
    uint8_t* stack = memory + PAGE_SIZE;
    vmm_guard_page(memory);
    strcpy(p->name, "idle");
    p->state = PROC_RUNNING;
    p->lock.rank = LOCK_THREAD;
    cpu->queue.rank = LOCK_QUEUE;
    p->kernel_stack = stack;
    p->kernel_stack_top = (uint64_t)(uintptr_t)stack + PROCESS_KERNEL_STACK_SIZE;
    p->cr3 = vmm_get_kernel_cr3();
    p->program = p;

    cpu_context_t* ctx = (cpu_context_t*)(uintptr_t)p->kernel_stack_top - 1;
    memset(ctx, 0, sizeof *ctx);
    ctx->rip = (uint64_t)(uintptr_t)process_idle_main;
    ctx->rflags = 2;
    ctx->cs = SEL_KERNEL_CS;
    ctx->ss = SEL_KERNEL_DS;
    ctx->rsp = p->kernel_stack_top - 8;
    p->kernel_rsp = (uint64_t)(uintptr_t)ctx;
}
