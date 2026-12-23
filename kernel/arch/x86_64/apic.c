/* The timer inside the processor: the clock of computers without a working PIT, as many laptops since 2016. */
#include "apic.h"
#include "entropy.h"
#include "io.h"
#include "klog.h"
#include "timer.h"
#include "vmm.h"

#define APIC_BASE     0xFEE00000ull
#define MSR_APIC_BASE 0x1B
#define BASE_ENABLE   (1u << 11)
#define BASE_X2       (1u << 10)

#define R_TASK        0x080
#define R_EOI         0x0B0
#define R_SPURIOUS    0x0F0
#define R_TIMER       0x320
#define R_LINT0       0x350
#define R_INITIAL     0x380
#define R_CURRENT     0x390
#define R_DIVIDE      0x3E0
#define LVT_MASKED    (1u << 16)
#define LVT_PERIODIC  (1u << 17)
#define LVT_EXTINT    0x700

static uint32_t period;                     /* of a tick, in the timer's own steps; 0: not in use */

static volatile uint32_t* reg(uint32_t r) { return (volatile uint32_t*)(uintptr_t)(APIC_BASE + r); }

static uint8_t rtc_second(void) {
    outb(0x70, 0x00);
    return inb(0x71);
}

/* Until the clock's next second begins: 0, or -1 if it stands still. */
static int next_second(void) {
    uint8_t now = rtc_second();
    for (uint64_t start = arch_cycles(); arch_cycles() - start < 20000000000ull; )
        if (rtc_second() != now) return 0;
    return -1;
}

int apic_timer_start(void) {
    uint32_t a = 1, b, c, d, lo, hi;
    asm volatile("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d));
    if (!(d & (1u << 9))) return -1;
    if (vmm_map_page_in(vmm_get_kernel_cr3(), APIC_BASE, APIC_BASE, PTE_WRITABLE | PTE_NOCACHE | PTE_WRITETHROUGH) != 0) return -1;

    asm volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(MSR_APIC_BASE));
    if (lo & BASE_X2) asm volatile("wrmsr" :: "a"(lo & ~(BASE_ENABLE | BASE_X2)), "d"(hi), "c"(MSR_APIC_BASE));    /* the only way back from x2APIC */
    asm volatile("wrmsr" :: "a"((lo & ~BASE_X2) | BASE_ENABLE), "d"(hi), "c"(MSR_APIC_BASE));

    *reg(R_TASK) = 0;
    *reg(R_SPURIOUS) = 0x100 | 39;          /* on; a false alarm goes where the PIC's go */
    *reg(R_LINT0) = LVT_EXTINT;             /* the PIC's interrupts (the keyboard) come in here */
    *reg(R_DIVIDE) = 3;                     /* by 16 */
    *reg(R_TIMER) = LVT_MASKED | 32;

    /* How fast it is, only the clock can say: one second from tick to tick. */
    if (next_second() != 0) return -1;
    *reg(R_INITIAL) = 0xFFFFFFFF;
    if (next_second() != 0) return -1;
    uint32_t steps = (0xFFFFFFFF - *reg(R_CURRENT)) / TIMER_HZ;
    if (steps < 100) return -1;

    outb(0x21, inb(0x21) | 1);              /* nothing from the PIT any more */
    *reg(R_TIMER) = LVT_PERIODIC | 32;      /* the vector of IRQ 0 */
    *reg(R_INITIAL) = steps;
    period = steps;
    klog_info("The processor's own timer is the clock");
    return 0;
}

void apic_timer_done(void) { if (period) *reg(R_EOI) = 0; }

/* As the PIT's counter in its mode 3: down to 0 twice in a tick. 0 when it is not in use. */
int apic_timer_count(uint32_t* count) {
    if (!period) return 0;
    *count = (uint32_t)((uint64_t)*reg(R_CURRENT) * 2 % period);
    return 1;
}
