/* The common lock (smp.h): what is behind it runs on one processor at a time. */
#include "smp.h"
#include "apic.h"
#include "entropy.h"
#include "panic.h"

#define PATIENCE 500000         /* cycles, some 0.2 ms */

#define FREE     (-1)

static volatile int owner;      /* the processor; the first has it from the start */
static volatile int waiting;    /* how many want it */

/* For the thread that runs here. Whoever looks first when it is free gets it, as in spinlock.c. */
void common_take(void) {
    int me = cpu_id();
    if (cpus[me].locks) panic("The common lock was taken after another");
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

void common_give(void) {
    asm volatile("" ::: "memory");
    owner = FREE;
}

/* Before the first process there is one processor, and nobody else. */
void common_lock(void) {
    uint64_t flags = arch_irq_save();
    process_t* t = this_cpu()->current;
    if (t && t->common++ == 0) common_take();
    arch_irq_restore(flags);
}

void common_unlock(void) {
    uint64_t flags = arch_irq_save();
    process_t* t = this_cpu()->current;
    if (t && --t->common == 0) common_give();
    arch_irq_restore(flags);
}

void common_hand_over(void) {
    if (!waiting) return;
    uint64_t flags = arch_irq_save();
    process_t* t = this_cpu()->current;
    if (t && t->common) {
        common_give();
        /* Only one that is running can take it, and that takes it at once. */
        for (uint64_t since = arch_cycles(); owner == FREE && arch_cycles() - since < PATIENCE / 10; ) asm volatile("pause");
        common_take();
    }
    arch_irq_restore(flags);
}

void cpu_halt(void) {
    uint64_t flags = arch_irq_save();
    cpu_t* cpu = this_cpu();
    process_t* t = cpu->current;
    int had = t ? t->common : 0;
    if (had) { t->common = 0; common_give(); }
    process_charge();
    cpu->since = 0;             /* nobody uses the time until the next interrupt */
    cpu->halted = cpu->asleep = 1;
    __sync_synchronize();
    if (!process_others_ready()) asm volatile("sti; hlt; cli" ::: "memory");    /* what comes from here on wakes us: queue_add() */
    cpu = this_cpu();           /* perhaps another one by now */
    cpu->halted = cpu->asleep = 0;
    process_charge();
    if (had) { common_take(); t->common = had; }
    arch_irq_restore(flags);
}

static volatile int stopping;

/* By an interrupt that cannot be turned off: they may be waiting for a lock of ours. */
void cpu_stop_others(void) {
    if (__sync_lock_test_and_set(&stopping, 1)) for (;;) asm volatile("cli; hlt");      /* two at once: one is enough */
    for (int i = 0; i < cpu_count; i++) if (i != cpu_id() && cpus[i].online) apic_send(cpus[i].apic_id, APIC_NMI);
}

void cpu_stop_if_asked(void) { while (stopping) asm volatile("cli; hlt"); }
