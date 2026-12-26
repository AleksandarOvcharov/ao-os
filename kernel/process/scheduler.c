/* The scheduler: how a processor goes from one thread to another. What is ready waits in queue.c, what sleeps in sleep.c. */
#include "process_internal.h"
#include "apic.h"
#include "entropy.h"
#include "panic.h"
#include "pci.h"
#include "thread.h"
#include "usb.h"

static int scheduling_enabled = 0;

void scheduler_start(void) {
    scheduling_enabled = 1;
    klog_info("Scheduler started");
}

void process_charge(void) {
    uint64_t flags = arch_irq_save(), now = arch_cycles();
    cpu_t* cpu = this_cpu();
    if (cpu->since && cpu->current && cpu->current->program) __sync_fetch_and_add(&cpu->current->program->cpu_time, now - cpu->since);
    cpu->since = now;
    arch_irq_restore(flags);
}

void process_yield(void) { asm volatile("int $0x81" ::: "memory"); }

void process_idle(void) {
    uint32_t before = timer_get_ticks();
    process_yield();
    if (timer_get_ticks() == before) cpu_halt();
}

/* Leaves the current thread for the next one that is ready. Returns the kernel stack to continue on: schedule_done()
 * comes next, there. Until then nobody else gets the thread that was left, because we are still on its stack. */
static uint64_t switch_from(uint64_t current_rsp) {
    cpu_t* cpu = this_cpu();
    process_t *old = cpu->current, *idle = &cpu->idle;
    if (cpu->locks) panic("A thread left the processor with a lock");

    process_charge();
    cpu->quantum = TIME_QUANTUM;
    cpu->hurry = cpu->halted = cpu->asleep = 0;
    process_t* next = queue_next();
    if (!next) {
        uint64_t flags = spin_lock(&old->lock);
        int goes_on = old == idle || old->state == PROC_RUNNING || old->state == PROC_READY;
        if (goes_on) old->state = PROC_RUNNING;
        spin_unlock(&old->lock, flags);
        if (goes_on) return current_rsp;
        next = idle;
    }

    if (old->common) common_give();
    old->kernel_rsp = current_rsp;
    cpu->leaving = old;

    uint64_t flags = spin_lock(&next->lock);
    next->state = PROC_RUNNING;
    next->on_cpu = 1;
    next->cpu = cpu_id();
    spin_unlock(&next->lock, flags);
    cpu->current = next;
    tss_set_rsp0(next->kernel_stack_top);
    tlb_use(next->cr3 & PTE_ADDR_MASK);
    return next->kernel_rsp;
}

void schedule_done(void) {
    cpu_t* cpu = this_cpu();
    process_t* old = cpu->leaving;
    if (!old) return;                   /* it goes on where it was */
    cpu->leaving = 0;

    uint64_t flags = spin_lock(&old->lock);
    int over = old->state == PROC_TERMINATED || old->state == PROC_FINISHED;
    if (!over) {
        old->on_cpu = 0;
        if (old->state == PROC_RUNNING) old->state = PROC_READY;
        if (old->state == PROC_READY && old != &cpu->idle) queue_add(old);
    }
    spin_unlock(&old->lock, flags);
    if (over) process_left(old);
    if (cpu->current->common) common_take();
}

/* Called from the int 0x81 handler: the current process gives up its turn. */
uint64_t schedule_yield(uint64_t current_rsp) {
    if (!scheduling_enabled || !this_cpu()->current) return current_rsp;
    return switch_from(current_rsp);
}

/* An interrupt in the kernel, where it was allowed: whoever waits for the common lock may have it for a moment. */
static void let_others_in(uint64_t current_rsp) {
    if ((((cpu_context_t*)(uintptr_t)current_rsp)->cs & 3) == 0) common_hand_over();
}

/* A tick of this processor's clock. */
static uint64_t tick(uint64_t current_rsp) {
    cpu_t* cpu = this_cpu();
    if (!cpu->halted) cpu->busy++;
    if (!scheduling_enabled || !cpu->current) return current_rsp;

    /* A program busy in user mode gets its signals here. */
    int fatal = signal_deliver((cpu_context_t*)(uintptr_t)current_rsp);
    if (fatal) thread_end_program(128 + fatal);
    else if (!cpu->hurry) {
        if (cpu->current == &cpu->idle) return current_rsp;     /* it looks for work itself, and starts the clock first */
        if (cpu->quantum > 1) {
            cpu->quantum--;
            return current_rsp;
        }
    }
    return switch_from(current_rsp);
}

uint64_t schedule_tick(uint64_t current_rsp) {
    let_others_in(current_rsp);
    common_lock();
    timer_tick();
    usb_tick();
    net_tick();
    common_unlock();
    process_wake_sleepers();
    return tick(current_rsp);
}

uint64_t schedule_cpu_tick(uint64_t current_rsp) {
    apic_done();
    let_others_in(current_rsp);
    return tick(current_rsp);
}

/* An interrupt of a device. Who slept urgently until it goes on here, or on a processor that has nothing to do. */
uint64_t schedule_device(uint64_t current_rsp, uint64_t n) {
    common_lock();
    pci_interrupted(n);
    common_unlock();
    return scheduling_enabled && this_cpu()->hurry ? switch_from(current_rsp) : current_rsp;
}

/* Another processor wants this one to look for work (it does, once it no longer halts), or the common lock. */
uint64_t schedule_nudge(uint64_t current_rsp) {
    apic_done();
    let_others_in(current_rsp);
    return current_rsp;
}
