#ifndef SMP_H
#define SMP_H

/* Several processors. Programs run on all of them at once; the kernel itself runs on one at a time
 * (kernel/smp/lock.c). So what was safe with a single processor still is: a process in the kernel
 * can only lose its turn where an interrupt may come, and "interrupts off" still means "alone". */

#include <stdint.h>
#include "process.h"

#define CPU_MAX 16

#define VECTOR_DEVICE   0x50    /* and the next ones: those that drivers get (kernel/drivers/pci/msi.c) */
#define DEVICE_VECTORS  8       /* also in boot/interrupt/device.asm */
#define VECTOR_NUDGE    0xF0    /* from another processor: something became ready, or it waits for the kernel */
#define VECTOR_FLUSH    0xF2    /* a page is gone: tlb_flush_here() */
#define VECTOR_TICK     0xF1    /* the clock of every processor but the first, which has IRQ 0 */
#define VECTOR_SPURIOUS 0xFF

typedef struct {
    process_t* current;
    process_t idle;             /* runs when nothing else can; not in the process table */
    uint32_t apic_id;
    volatile int online;
    uint32_t locks;             /* the spinlocks it has, a bit for each rank */
    volatile int flush;         /* it must forget the pages it remembers */
    volatile int halted;        /* waits for an interrupt, without the kernel */
    int was_halted;             /* when the last interrupt came */
    uint32_t quantum;           /* ticks left for the current process */
    uint64_t since;             /* arch_cycles() up to which its time is counted (process_charge); 0: it is halted */
    uint64_t busy;              /* clock ticks that did not find it halted */
} cpu_t;

extern cpu_t cpus[CPU_MAX];
extern int cpu_count;

/* Which processor this is, by its task register: programs cannot change that. Ask with interrupts off. */
static inline int cpu_id(void) {
    uint16_t tr;
    asm volatile("str %0" : "=r"(tr));
    return tr < 0x38 ? 0 : (tr - 0x38) >> 4;        /* SEL_TSS; none yet: the first, starting */
}
static inline cpu_t* this_cpu(void) { return &cpus[cpu_id()]; }

/* ── The kernel's lock. The first processor has it from the start. ── */
void kernel_enter(void);        /* every way in, with interrupts off; nothing if it has it already */
void kernel_leave(void);        /* on the way to a program */
void kernel_hand_over(void);    /* lets those in who wait. Only where an interrupt was allowed. */

void cpu_halt(void);            /* until the next interrupt; the others may have the kernel meanwhile */
int  cpu_nudge(void);           /* something is ready: wakes a processor that has nothing to do. 0: there is none */

/* kernel/smp/flush.c: after a page was taken out of a program's tables. Returns when no other processor
 * remembers it any more. */
#define TLB_ALL 0               /* a page of the kernel's: it is in the tables of all */
void tlb_flush_others(uint64_t cr3);
void tlb_flush_here(void);      /* if this one was asked to. Needs no lock. */

void smp_init(void);            /* starts the others */
void cpu_clock(int on);         /* this processor's ticks; those of the first never stop */

/* kernel/process/idle.c */
void process_init_idle(cpu_t* cpu, uint8_t* stack);
void process_idle_main(void) __attribute__((noreturn));

#endif
