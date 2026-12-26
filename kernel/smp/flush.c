/* Each processor remembers where pages are. When one is taken from a program whose threads run on others too,
 * those must forget it before the page gets a new owner. */
#include "smp.h"
#include "apic.h"
#include "entropy.h"
#include "vmm.h"

/* The caller has the kernel. So the others are in a program, halted, or waiting for the kernel with interrupts
 * off; there kernel/smp/lock.c looks for itself. None can go to another program meanwhile. */
void tlb_flush_others(uint64_t cr3) {
    uint64_t flags = arch_irq_save();
    int me = cpu_id();
    for (int i = 0; i < cpu_count; i++) {
        if (i == me || !cpus[i].online || (cr3 != TLB_ALL && (cpus[i].current->cr3 & PTE_ADDR_MASK) != (cr3 & PTE_ADDR_MASK))) continue;
        cpus[i].flush = 1;
        apic_send(cpus[i].apic_id, VECTOR_FLUSH);
    }
    for (int i = 0; i < cpu_count; i++) while (cpus[i].flush && i != me) asm volatile("pause");
    arch_irq_restore(flags);
}

void tlb_flush_here(void) {
    cpu_t* cpu = this_cpu();
    if (!cpu->flush) return;
    vmm_set_cr3(vmm_get_cr3());
    cpu->flush = 0;
}

/* VECTOR_FLUSH (boot/interrupt/irq.asm), without the kernel's lock: whoever asks has it. */
void tlb_flush_interrupt(void) {
    tlb_flush_here();
    apic_done();
}
