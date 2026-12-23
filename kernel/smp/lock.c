/* One processor in the kernel at a time. Who asked first gets in first.
 * shortcut: programs that mostly call the kernel do not get faster with more processors; give the
 * parts that take long (TLS, FAT) locks of their own when that is what is slow. */
#include "smp.h"
#include "apic.h"
#include "entropy.h"

#define PATIENCE 500000         /* cycles, some 0.2 ms */

static volatile uint32_t next_ticket = 1, serving;
static volatile int owner;

static void take(int me) {
    uint32_t ticket = __sync_fetch_and_add(&next_ticket, 1);
    uint64_t since = arch_cycles();
    while (serving != ticket) {
        asm volatile("pause");
        /* A long call: its next clock tick would let us in, but that can be 10 ms away. */
        int who = owner;
        if (arch_cycles() - since > PATIENCE && who >= 0) {
            apic_send(cpus[who].apic_id, VECTOR_NUDGE);
            since = arch_cycles();
        }
    }
    owner = me;
    asm volatile("" ::: "memory");
}

void kernel_enter(void) {
    int me = cpu_id();
    cpus[me].was_halted = cpus[me].halted;
    cpus[me].halted = 0;
    if (owner != me) take(me);
}

void kernel_leave(void) {
    asm volatile("" ::: "memory");
    owner = -1;
    serving++;                  /* only the owner writes it */
}

void kernel_hand_over(void) {
    if (next_ticket == serving + 1) return;
    kernel_leave();
    take(cpu_id());
}

void cpu_halt(void) {
    uint64_t flags = arch_irq_save();
    this_cpu()->halted = 1;
    kernel_leave();
    asm volatile("sti; hlt; cli" ::: "memory");
    kernel_enter();             /* perhaps on another processor by now */
    process_t* p = this_cpu()->current;
    if (p && p->state == PROC_TERMINATED) process_yield();      /* killed meanwhile: never comes back */
    arch_irq_restore(flags);
}

void cpu_nudge(void) {
    uint64_t flags = arch_irq_save();
    int me = cpu_id();
    for (int i = 0; i < cpu_count; i++) {
        if (i == me || !cpus[i].halted) continue;
        cpus[i].halted = 0;     /* the next one that gets ready is for another */
        apic_send(cpus[i].apic_id, VECTOR_NUDGE);
        break;
    }
    arch_irq_restore(flags);
}
