/* Each processor remembers where pages are. When one is taken from a program whose threads run on others too,
 * those must forget it before the page gets a new owner. */
#include "smp.h"
#include "apic.h"
#include "entropy.h"
#include "vmm.h"

/* It is said first and done then: whoever took a page out of the tables before it was said is heard by the
 * processor itself, as it loads them, and whoever did after sees that it has to ask. */
void tlb_use(uint64_t cr3) {
    cpu_t* cpu = this_cpu();
    if (cpu->cr3 == cr3) return;
    cpu->cr3 = cr3;
    __sync_synchronize();
    vmm_set_cr3(cr3);
}

/* Several may ask at once, also each other: who waits here does as asked too. A processor that has its interrupts
 * off is waiting for a lock, and looks for itself there, or turns them on soon. */
void tlb_flush_others(uint64_t cr3) {
    uint64_t flags = arch_irq_save();
    int me = cpu_id();
    uint32_t want[CPU_MAX] = { 0 };
    __sync_synchronize();
    for (int i = 0; i < cpu_count; i++) {
        if (i == me || !cpus[i].online || (cr3 != TLB_ALL && cpus[i].cr3 != cr3)) continue;
        want[i] = __sync_add_and_fetch(&cpus[i].flush_wanted, 1);
        apic_send(cpus[i].apic_id, VECTOR_FLUSH);
    }
    for (int i = 0; i < cpu_count; i++)
        while (want[i] && (int32_t)(cpus[i].flush_done - want[i]) < 0) { asm volatile("pause"); tlb_flush_here(); }
    arch_irq_restore(flags);
}

/* With interrupts off */
void tlb_flush_here(void) {
    cpu_t* cpu = this_cpu();
    uint32_t wanted = cpu->flush_wanted;
    if (wanted == cpu->flush_done) return;
    vmm_set_cr3(vmm_get_cr3());
    cpu->flush_done = wanted;
}

/* VECTOR_FLUSH (boot/interrupt/irq.asm) */
void tlb_flush_interrupt(void) {
    tlb_flush_here();
    apic_done();
}
