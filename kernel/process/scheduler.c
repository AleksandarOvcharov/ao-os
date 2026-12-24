/* The timer-driven round-robin scheduler and sleeping. */
#include "process_internal.h"
#include "panic.h"
#include "entropy.h"

static int scheduling_enabled = 0;

static uint32_t ticks_remaining = TIME_QUANTUM;

void scheduler_start(void) {
    scheduling_enabled = 1;
    klog_info("Scheduler started");
}

/* Returns an urgent process that woke, or 0. */
static process_t* wake_sleepers(void) {
    process_t* urgent = 0;
    uint64_t now = timer_get_ticks();
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_SLEEPING && processes[i].wake_tick <= now) {
            processes[i].wake_tick = 0;
            processes[i].state = PROC_READY;
            if (processes[i].urgent) urgent = &processes[i];
        }
    }
    return urgent;
}

/* Lets another ready process run now (int 0x81, irq.asm). Returns at once if there is none. */
static void yield(void) { asm volatile("int $0x81" ::: "memory"); }

static uint64_t measured;       /* until here the time is given to somebody */

uint64_t process_clock(void) {
    uint64_t flags = arch_irq_save();
    uint32_t lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    uint64_t now = (uint64_t)hi << 32 | lo;
    if (current_process && current_process->state == PROC_RUNNING && !current_process->waiting) current_process->cpu_time += now - measured;
    measured = now;
    arch_irq_restore(flags);
    return now;
}

static void halt(void) {
    process_clock();
    current_process->waiting = 1;
    asm volatile("sti; hlt");
    process_clock();
    current_process->waiting = 0;
}

void process_idle(void) {
    uint32_t before = timer_get_ticks();
    yield();
    if (timer_get_ticks() == before) halt();
}

void process_sleep_ticks(uint64_t ticks) {
    if (!current_process || current_process->pid == 0 || ticks == 0) return;
    process_clock();
    current_process->wake_tick = timer_get_ticks() + ticks;
    current_process->state = PROC_SLEEPING;
    while (current_process->state == PROC_SLEEPING) {
        yield();
        if (current_process->state == PROC_SLEEPING) halt();
        if (signal_interrupted()) {          /* wake early for the handler */
            current_process->state = PROC_RUNNING;
            break;
        }
    }
}

/* Leaves the current process and picks next, or the next ready one in turn if
 * next is 0. Returns the kernel stack to continue on. */
static uint64_t switch_from(uint64_t current_rsp, process_t* next) {
    /* A large frame may step over the guard: look at where the stack is now as well. */
    if (current_rsp < (uint64_t)(uintptr_t)current_process->kernel_stack ||
        *(uint64_t*)(uintptr_t)current_process->kernel_stack != STACK_GUARD) panic("Kernel stack overflow");

    process_clock();
    /* Save current process state */
    current_process->kernel_rsp = current_rsp;
    if (current_process->state == PROC_RUNNING) {
        current_process->state = PROC_READY;
    }

    /* Find next ready process (round-robin). An urgent one runs in between: after it the turn goes on
     * from where it was, or the process behind it would win every time. */
    static int turn;
    if (!current_process->urgent) turn = (int)(current_process - processes);
    int start = turn;
    for (int i = 1; i <= MAX_PROCESSES && !next; i++) {
        int idx = (start + i) % MAX_PROCESSES;
        if (processes[idx].state == PROC_READY) {
            next = &processes[idx];
        }
    }

    if (!next) {
        /* No ready process, continue with current if possible */
        if (current_process->state == PROC_READY) {
            current_process->state = PROC_RUNNING;
        }
        return current_rsp;
    }

    /* Context switch */
    next->state = PROC_RUNNING;
    current_process = next;

    /* Update TSS RSP0 for ring 3 -> ring 0 transitions */
    tss_set_rsp0(next->kernel_stack_top);
    if ((vmm_get_cr3() & PTE_ADDR_MASK) != (next->cr3 & PTE_ADDR_MASK)) {
        vmm_set_cr3(next->cr3);
    }

    ticks_remaining = TIME_QUANTUM;

    return next->kernel_rsp;
}

/* Called from the int 0x81 handler: the current process gives up its turn. */
uint64_t schedule_yield(uint64_t current_rsp) {
    if (!scheduling_enabled || !current_process) return current_rsp;
    return switch_from(current_rsp, 0);
}

/* Called from timer IRQ handler (interrupt.asm).
 * Returns the kernel stack pointer to restore (may be a different process). */
uint64_t schedule_tick(uint64_t current_rsp) {
    timer_tick();
    process_t* urgent = wake_sleepers();
    net_tick();

    if (!scheduling_enabled || !current_process) return current_rsp;

    /* A program busy in user mode gets its signals here. */
    int fatal = signal_deliver((cpu_context_t*)(uintptr_t)current_rsp);
    if (fatal) process_die(current_process, 128 + fatal);

    if (urgent) return switch_from(current_rsp, urgent);

    if (current_process->state != PROC_TERMINATED &&
        current_process->state != PROC_BLOCKED &&
        current_process->state != PROC_SLEEPING) {
        if (ticks_remaining > 0) ticks_remaining--;
        if (ticks_remaining > 0) return current_rsp;
        ticks_remaining = TIME_QUANTUM;
    }
    return switch_from(current_rsp, 0);
}
