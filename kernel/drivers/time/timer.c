#include "timer.h"
#include "sound.h"
#include "speaker.h"
#include "apic.h"
#include "klog.h"
#include "io.h"
#include "entropy.h"
#include "vga.h"
#include "iommu.h"
#include "smp.h"

static volatile uint32_t system_ticks = 0;

static void timer_handler(void) {
    system_ticks++;
    speaker_tick();
    sound_tick();
    if (system_ticks % TIMER_HZ == 0) { terminal_status_update(); iommu_check(); }
    entropy_event(ENTROPY_TIMER);
}

void timer_phase(uint32_t hz) {
    uint32_t divisor = PIT_FREQUENCY / hz;

    outb(0x43, 0x36);

    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
}

void timer_init(uint32_t frequency) {
    system_ticks = 0;
    timer_phase(frequency);
}

void timer_check(void) {
    uint32_t before = system_ticks;
    for (uint64_t start = arch_cycles(); arch_cycles() - start < 200000000ull; )        /* many ticks on any computer */
        if (system_ticks != before) return;
    klog_warn("The PIT does not tick");
    if (apic_timer_start() != 0) klog_error("No clock: AO OS cannot go on");
}

void timer_tick(void) {
    timer_handler();
    apic_timer_done();
}

uint32_t timer_get_ticks(void) {
    return system_ticks;
}

void timer_wait(uint32_t ticks) {
    uint32_t end_tick = system_ticks + ticks;
    while (system_ticks < end_tick) {
        cpu_halt();
    }
}

stopwatch_t stopwatch_start(void) { return (stopwatch_t){ arch_pit_count(), 0, system_ticks, arch_cycles() }; }

/* The timer's counter runs down to 0 twice in a tick. */
int stopwatch_ms(stopwatch_t* t) {
    uint32_t now = arch_pit_count();
    if (now > t->last) t->passes++;
    t->last = now;
    int ticks = (int)(system_ticks - t->began);
    return t->passes / 2 > ticks ? t->passes * (1000 / TIMER_HZ / 2) : ticks * (1000 / TIMER_HZ);
}
