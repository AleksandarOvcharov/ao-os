/* The x86-64 sources of randomness. */
#include "apic.h"
#include "entropy.h"
#include "io.h"
#include "spinlock.h"

uint64_t arch_cycles(void) {
    uint32_t lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

uint64_t arch_irq_save(void) {
    uint64_t flags;
    asm volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

void arch_irq_restore(uint64_t flags) {
    asm volatile("pushq %0; popfq" :: "r"(flags) : "memory", "cc");
}

/* Latches channel 0 and reads its 16-bit counter. */
uint32_t arch_pit_count(void) {
    uint32_t count;
    if (apic_timer_count(&count)) return count;
    static spinlock_t lock = SPINLOCK(LOCK_PORTS);
    uint64_t flags = spin_lock(&lock);
    outb(0x43, 0x00);
    uint32_t low = inb(0x40);
    uint32_t high = inb(0x40);
    spin_unlock(&lock, flags);
    return low | (high << 8);
}

static void cpuid(uint32_t leaf, uint32_t* a, uint32_t* b, uint32_t* c, uint32_t* d) {
    asm volatile("cpuid" : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d) : "a"(leaf), "c"(0));
}

int arch_hw_random(uint64_t* out) {
    uint32_t a, b, c, d, max;
    int rdseed = 0, rdrand;
    cpuid(0, &max, &b, &c, &d);
    if (max >= 7) {
        cpuid(7, &a, &b, &c, &d);
        rdseed = (b >> 18) & 1;
    }
    cpuid(1, &a, &b, &c, &d);
    rdrand = (c >> 30) & 1;

    for (int tries = 0; rdseed && tries < 32; tries++) {
        uint8_t ok;
        asm volatile("rdseed %0; setc %1" : "=r"(*out), "=qm"(ok) :: "cc");
        if (ok) return 1;
    }
    for (int tries = 0; rdrand && tries < 32; tries++) {
        uint8_t ok;
        asm volatile("rdrand %0; setc %1" : "=r"(*out), "=qm"(ok) :: "cc");
        if (ok) return 1;
    }
    return 0;
}
