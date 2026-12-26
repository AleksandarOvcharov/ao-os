/* One processor in the kernel at a time.
 * shortcut: programs that mostly call the kernel do not get faster with more processors; give the
 * parts that take long (TLS, FAT) locks of their own when that is what is slow. */
#include "smp.h"
#include "apic.h"
#include "entropy.h"

#define PATIENCE 500000         /* cycles, some 0.2 ms */

#define FREE     (-1)

static volatile int owner;      /* the first processor has it from the start */
static volatile int waiting;    /* how many want it */

/* Whoever looks first when it is free gets it. Not in the order they came: under a hypervisor the next
 * in line may not be running just then, and everyone would wait for it. */
static void take(int me) {
    if (__sync_bool_compare_and_swap(&owner, FREE, me)) return;
    __sync_fetch_and_add(&waiting, 1);
    uint64_t since = arch_cycles();
    while (owner != FREE || !__sync_bool_compare_and_swap(&owner, FREE, me)) {
        asm volatile("pause");
        tlb_flush_here();           /* its interrupt cannot come in now, and who asked waits for us */
        /* A long call: its next clock tick would let us in, but that can be 10 ms away. */
        int who = owner;
        if (arch_cycles() - since > PATIENCE && who != FREE) {
            apic_send(cpus[who].apic_id, VECTOR_NUDGE);
            since = arch_cycles();
        }
    }
    __sync_fetch_and_sub(&waiting, 1);
}

void kernel_enter(void) {
    int me = cpu_id();
    cpus[me].was_halted = cpus[me].halted;
    cpus[me].halted = 0;
    if (owner != me) take(me);
}

void kernel_leave(void) {
    asm volatile("" ::: "memory");
    owner = FREE;
}

void kernel_hand_over(void) {
    if (!waiting) return;
    kernel_leave();
    /* Only one that is running can take it, and that takes it at once. */
    for (uint64_t since = arch_cycles(); owner == FREE && arch_cycles() - since < PATIENCE / 10; ) asm volatile("pause");
    take(cpu_id());
}

void cpu_halt(void) {
    uint64_t flags = arch_irq_save();
    process_charge();
    this_cpu()->since = 0;      /* nobody uses the time until the next interrupt */
    this_cpu()->halted = 1;
    kernel_leave();
    asm volatile("sti; hlt; cli" ::: "memory");
    kernel_enter();             /* perhaps on another processor by now */
    process_charge();
    process_t* p = this_cpu()->current;
    if (p && p->state == PROC_TERMINATED) process_yield();      /* killed meanwhile: never comes back */
    arch_irq_restore(flags);
}

int cpu_nudge(void) {
    uint64_t flags = arch_irq_save();
    int me = cpu_id(), found = 0;
    for (int i = 0; i < cpu_count && !found; i++) {
        if (i == me || !cpus[i].halted) continue;
        cpus[i].halted = 0;     /* the next one that gets ready is for another */
        apic_send(cpus[i].apic_id, VECTOR_NUDGE);
        found = 1;
    }
    arch_irq_restore(flags);
    return found;
}
