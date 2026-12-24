/* The PC speaker: channel 2 of the timer chip makes its tone */
#include "speaker.h"
#include "entropy.h"
#include "io.h"

static volatile uint32_t left;                 /* ticks until it is silent */

void speaker_beep(int hz, uint32_t ticks) {
    int count = 1193182 / hz;
    uint64_t flags = arch_irq_save();
    outb(0x43, 0xB6);                           /* channel 2, both bytes, a square wave */
    outb(0x42, (uint8_t)count);
    outb(0x42, (uint8_t)(count >> 8));
    outb(0x61, inb(0x61) | 3);
    left = ticks;
    arch_irq_restore(flags);
}

void speaker_tick(void) {
    if (left && --left == 0) outb(0x61, inb(0x61) & ~3);
}
