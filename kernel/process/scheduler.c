/* The timer-driven round-robin scheduler and sleeping. */
#include "process_internal.h"

static int scheduling_enabled = 0;

static uint32_t ticks_remaining = TIME_QUANTUM;

void scheduler_start(void) {
    scheduling_enabled = 1;
    klog_info("Scheduler started");
}

static void wake_sleepers(void) {
    uint64_t now = timer_get_ticks();
    for (int i = 1; i < MAX_PROCESSES; i++) {
        if (processes[i].state == PROC_SLEEPING && processes[i].wake_tick <= now) {
            processes[i].wake_tick = 0;
            processes[i].state = PROC_READY;
        }
    }
}

void process_sleep_ticks(uint64_t ticks) {
    if (!current_process || current_process->pid == 0 || ticks == 0) return;
    current_process->wake_tick = timer_get_ticks() + ticks;
    current_process->state = PROC_SLEEPING;
    while (current_process->state == PROC_SLEEPING) {
        asm volatile("sti; hlt");
        if (signal_interrupted()) {          /* wake early for the handler */
            current_process->state = PROC_RUNNING;
            break;
        }
    }
}

/* Called from timer IRQ handler (interrupt.asm).
 * Returns the kernel stack pointer to restore (may be a different process). */
uint64_t schedule_tick(uint64_t current_rsp) {
    timer_tick();
    wake_sleepers();
    net_tick();

    if (!scheduling_enabled || !current_process) return current_rsp;

    /* A program busy in user mode gets its signals here. */
    int fatal = signal_deliver((cpu_context_t*)(uintptr_t)current_rsp);
    if (fatal) process_die(current_process, 128 + fatal);

    /* Check if we need to switch */
    int need_switch = 0;

    if (current_process->state == PROC_TERMINATED ||
        current_process->state == PROC_BLOCKED ||
        current_process->state == PROC_SLEEPING) {
        need_switch = 1;
    } else {
        if (ticks_remaining > 0) ticks_remaining--;
        if (ticks_remaining == 0) {
            ticks_remaining = TIME_QUANTUM;
            need_switch = 1;
        }
    }

    if (!need_switch) return current_rsp;

    /* Save current process state */
    current_process->kernel_rsp = current_rsp;
    if (current_process->state == PROC_RUNNING) {
        current_process->state = PROC_READY;
    }

    /* Find next ready process (round-robin) */
    process_t* next = 0;
    int start = (int)(current_process - processes);
    for (int i = 1; i <= MAX_PROCESSES; i++) {
        int idx = (start + i) % MAX_PROCESSES;
        if (processes[idx].state == PROC_READY) {
            next = &processes[idx];
            break;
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
