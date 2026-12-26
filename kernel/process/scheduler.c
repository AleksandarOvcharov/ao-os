/* The scheduler: which process runs on which processor, and sleeping.
 *
 * The process table is the one queue for all processors, and the ready processes take turns in it:
 * a processor that has nothing to do takes the next one, so none waits while another could run it. */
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

void process_ready(process_t* p) {
    p->state = PROC_READY;
    cpu_nudge();
}

/* Returns an urgent process that woke, or 0. */
static process_t* wake_sleepers(void) {
    process_t* urgent = 0;
    uint64_t now = timer_get_ticks();
    for (int i = 0; i < process_slots; i++) {
        int timed = processes[i].state == PROC_SLEEPING || (processes[i].state == PROC_BLOCKED && processes[i].wake_tick);
        if (timed && processes[i].wake_tick <= now) {
            processes[i].wake_tick = 0;
            if (processes[i].urgent) {
                processes[i].state = PROC_READY;
                urgent = &processes[i];
            } else {
                process_ready(&processes[i]);
            }
        }
    }
    return urgent;
}

void process_charge(void) {
    uint64_t flags = arch_irq_save(), now = arch_cycles();
    cpu_t* cpu = this_cpu();
    if (cpu->since && cpu->current && cpu->current->program) cpu->current->program->cpu_time += now - cpu->since;
    cpu->since = now;
    arch_irq_restore(flags);
}

void process_yield(void) { asm volatile("int $0x81" ::: "memory"); }

void process_idle(void) {
    uint32_t before = timer_get_ticks();
    process_yield();
    if (timer_get_ticks() == before) cpu_halt();
}

void process_sleep_ticks(uint64_t ticks) {
    process_t* self = thread_current();
    if (!self || self->pid == 0 || ticks == 0) return;
    uint64_t flags = arch_irq_save();
    self->wake_tick = timer_get_ticks() + ticks;
    do {
        self->state = PROC_SLEEPING;
        process_yield();
    } while (!signal_interrupted() && self->wake_tick);     /* a signal to act on ends it early */
    self->wake_tick = 0;
    arch_irq_restore(flags);
}

int process_others_ready(void) {
    for (int i = 0; scheduling_enabled && i < process_slots; i++) if (processes[i].state == PROC_READY && !processes[i].on_cpu) return 1;
    return 0;
}

void process_sleep_urgent(const void* what, uint64_t ticks) {
    process_t* self = thread_current();
    int before = self->urgent;
    self->urgent = 1;
    process_wait_on_for(what, ticks);
    self->urgent = before;
}

int process_wait_on_for(const void* what, uint64_t ticks) {
    process_t* self = thread_current();
    self->waits_for = what;
    self->wake_tick = ticks ? timer_get_ticks() + ticks : 0;
    self->state = PROC_BLOCKED;
    process_yield();
    self->waits_for = 0;
    if (self->state == PROC_BLOCKED) {  /* no scheduler yet */
        self->state = PROC_RUNNING;
        cpu_halt();
    }
    int over = ticks && !self->wake_tick;
    self->wake_tick = 0;
    return over ? -1 : 0;
}

void process_wait_on(const void* what) { process_wait_on_for(what, 0); }

int process_wake(const void* what, int count) {
    int woken = 0;
    uint64_t flags = arch_irq_save();
    for (int i = 0; i < process_slots && woken < count; i++) {
        if (processes[i].state != PROC_BLOCKED || processes[i].waits_for != what) continue;
        processes[i].waits_for = 0;         /* it counts once, also if it does not run before the next call */
        if (processes[i].urgent) processes[i].state = PROC_READY;       /* schedule_device() finds it a processor */
        else process_ready(&processes[i]);
        woken++;
    }
    arch_irq_restore(flags);
    return woken;
}

void process_wake_all(const void* what) { process_wake(what, process_slots); }

/* The next one in turn. The turn is common to all processors, so everyone gets one. */
static process_t* next_ready(void) {
    static int last;
    for (int i = 1; i <= process_slots; i++) {
        int at = (last + i) % process_slots;
        if (processes[at].state != PROC_READY || processes[at].on_cpu) continue;
        last = at;
        return &processes[at];
    }
    return 0;
}

/* Leaves the current process and picks next, or the next ready one in turn if
 * next is 0. Returns the kernel stack to continue on. */
static uint64_t switch_from(uint64_t current_rsp, process_t* next) {
    cpu_t* cpu = this_cpu();
    process_t* old = cpu->current;

    process_charge();
    cpu->quantum = TIME_QUANTUM;
    int goes_on = old->state == PROC_RUNNING || old->state == PROC_READY;
    if (!next) next = next_ready();
    if (!next) next = goes_on ? old : &cpu->idle;

    old->kernel_rsp = current_rsp;
    old->on_cpu = 0;                    /* we are still on its stack, but nobody else gets in before we have left it */
    if (goes_on) old->state = PROC_READY;
    next->state = PROC_RUNNING;
    next->on_cpu = 1;
    cpu->current = next;
    if (next == old) return current_rsp;

    if (old->state == PROC_TERMINATED) process_wake_all(processes);     /* now it can be reaped */
    tss_set_rsp0(next->kernel_stack_top);
    if ((vmm_get_cr3() & PTE_ADDR_MASK) != (next->cr3 & PTE_ADDR_MASK)) vmm_set_cr3(next->cr3);
    return next->kernel_rsp;
}

/* Called from the int 0x81 handler: the current process gives up its turn. */
uint64_t schedule_yield(uint64_t current_rsp) {
    if (!scheduling_enabled || !this_cpu()->current) return current_rsp;
    return switch_from(current_rsp, 0);
}

/* An interrupt in the kernel, where it was allowed: whoever waits for the kernel may have it for a moment. */
static void let_others_in(uint64_t current_rsp) {
    if ((((cpu_context_t*)(uintptr_t)current_rsp)->cs & 3) == 0) kernel_hand_over();
}

/* A tick of this processor's clock. */
static uint64_t tick(uint64_t current_rsp, process_t* urgent) {
    cpu_t* cpu = this_cpu();
    if (!cpu->was_halted) cpu->busy++;
    if (!scheduling_enabled || !cpu->current) return current_rsp;

    /* A program busy in user mode gets its signals here. */
    int fatal = signal_deliver((cpu_context_t*)(uintptr_t)current_rsp);
    if (fatal) thread_end_program(cpu->current, 128 + fatal);

    if (urgent) return switch_from(current_rsp, urgent);

    if (cpu->current == &cpu->idle) return current_rsp;         /* it looks for work itself, and starts the clock first */
    if ((cpu->current->state == PROC_RUNNING || cpu->current->state == PROC_READY) && cpu->quantum > 1) {
        cpu->quantum--;
        return current_rsp;
    }
    return switch_from(current_rsp, 0);
}

uint64_t schedule_tick(uint64_t current_rsp) {
    let_others_in(current_rsp);
    timer_tick();
    usb_tick();
    process_t* urgent = wake_sleepers();
    net_tick();
    return tick(current_rsp, urgent);
}

uint64_t schedule_cpu_tick(uint64_t current_rsp) {
    apic_done();
    let_others_in(current_rsp);
    return tick(current_rsp, 0);
}

/* An interrupt of a device. Who slept urgently until it goes on here, unless this processor has work and another has none. */
uint64_t schedule_device(uint64_t current_rsp, uint64_t n) {
    pci_interrupted(n);
    cpu_t* cpu = this_cpu();
    for (int i = 0; scheduling_enabled && i < process_slots; i++) {
        if (!processes[i].urgent || processes[i].state != PROC_READY || processes[i].on_cpu) continue;
        return cpu->current != &cpu->idle && cpu_nudge() ? current_rsp : switch_from(current_rsp, &processes[i]);
    }
    return current_rsp;
}

/* Another processor wants this one to look for work (it does, once it no longer halts), or the kernel. */
uint64_t schedule_nudge(uint64_t current_rsp) {
    apic_done();
    let_others_in(current_rsp);
    return current_rsp;
}
