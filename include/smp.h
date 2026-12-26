#ifndef SMP_H
#define SMP_H

/* Several processors, which run programs and the kernel at once.
 *
 * What they share has a lock of its own: spinlock.h lists those that are held for a few instructions, with their
 * order, and kmutex.h and fs.h have the two kinds that a thread may sleep with. All else is behind the common lock,
 * which one processor has at a time. It belongs to a thread: one that sleeps, halts or loses its turn gives it back
 * and has it again when it goes on, and an interrupt in between that wants it, or a processor that waited long, may
 * have it for a moment where interrupts are allowed. So what is behind it is as safe as with one processor, and
 * "interrupts off" there means "alone". The threads of the kernel always have it (shells, desktop, USB); of
 * the system calls those in needs_common(), kernel/syscall/dispatch.c.
 *
 * The order: a sleeping lock, the common lock, spinlocks. Who waits for a sleeping lock gives the common one back. */

#include <stdint.h>
#include "process.h"
#include "spinlock.h"

#define CPU_MAX 16

#define VECTOR_DEVICE   0x50    /* and the next ones: those that drivers get (kernel/drivers/pci/msi.c) */
#define DEVICE_VECTORS  8       /* also in boot/interrupt/device.asm */
#define VECTOR_NUDGE    0xF0    /* from another processor: something became ready, or it waits for the common lock */
#define VECTOR_FLUSH    0xF2    /* a page is gone: tlb_flush_here() */
#define VECTOR_TICK     0xF1    /* the clock of every processor but the first, which has IRQ 0 */
#define VECTOR_SPURIOUS 0xFF

typedef struct {
    process_t* current;
    process_t idle;             /* runs when nothing else can; not in the process table */
    uint32_t apic_id;
    volatile int online;
    uint32_t locks;             /* the spinlocks it has, a bit for each rank */
    volatile uint64_t cr3;      /* the tables it uses */
    volatile uint32_t flush_wanted, flush_done;     /* how often it was asked to forget the pages it remembers, and did */

    /* What waits to run here (kernel/process/queue.c) */
    spinlock_t queue;
    process_t *first, *last;
    volatile int ready;         /* how many */
    volatile int asleep;        /* halts, or is about to, and an interrupt must wake it when something gets ready */
    int hurry;                  /* something urgent waits: at the end of this interrupt */

    process_t* leaving;         /* whose stack it was on until just now: schedule_done() */
    int halted;                 /* so this clock tick was not used */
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

/* ── The common lock. The first processor has it from the start. ── */
void common_lock(void);         /* as often as one likes; as many times back. Also in interrupts */
void common_unlock(void);
void common_hand_over(void);    /* lets those in who wait, if the caller has it. Only where an interrupt was allowed. */
void common_take(void);         /* only for the scheduler: when a thread that has it leaves a processor or comes back */
void common_give(void);

void cpu_halt(void);            /* until the next interrupt, unless something is ready; others may have the common lock meanwhile */

/* kernel/smp/flush.c: after a page was taken out of a program's tables. Returns when no other processor
 * remembers it any more. */
#define TLB_ALL 0               /* a page of the kernel's: it is in the tables of all */
void tlb_flush_others(uint64_t cr3);
void tlb_flush_here(void);      /* if this one was asked to: for loops that wait with interrupts off */
void tlb_use(uint64_t cr3);     /* the only way to other tables, once there are several processors */

/* For a panic: whoever else runs could draw over it, or go on writing what is wrong to the disk. */
void cpu_stop_others(void);
void cpu_stop_if_asked(void);

void smp_init(void);            /* starts the others */
void cpu_clock(int on);         /* this processor's ticks; those of the first never stop */

/* kernel/process/idle.c */
void process_init_idle(cpu_t* cpu, uint8_t* stack);
void process_idle_main(void) __attribute__((noreturn));

#endif
