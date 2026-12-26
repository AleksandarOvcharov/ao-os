/* Waiting for a disk: one that interrupts, or that has to be asked. The second kind is slow when others are at work: a
 * command that takes longer than SHORT ends for us only at the next tick, so 64 KB in 10 ms, 6 MB/s.
 * After an interrupt we run at once. Who only copies from a fast disk would so leave nothing to the others: it goes to the
 * end of the line after each TURN. */
#include "disk.h"
#include "entropy.h"
#include "keyboard.h"
#include "process.h"
#include "smp.h"

#define INTERRUPTS 0x200u                       /* in the flags: they were on */
#define SHORT      1000000u                     /* cycles, less than a millisecond: most commands of an SSD end before */
#define TURN       200000000u                   /* cycles, some 50 to 100 ms: about as long as anybody may run */

static uint64_t since, ran;                     /* when a sleep was over, and how long we ran after all of them */

static void sleep(const void* what) {
    ran += arch_cycles() - since;
    if (ran > TURN) { ran = 0; process_yield(); }
    else process_sleep_urgent(what, 1, 0);      /* not longer: an interrupt may get lost */
    since = arch_cycles();
}

int disk_pause(stopwatch_t* t, int ms, volatile int* rang) {
    if (stopwatch_ms(t) > ms) return -1;
    uint64_t flags = arch_irq_save();
    if (rang && *rang) *rang = 0;               /* it did since the caller looked */
    else if (!(flags & INTERRUPTS)) ps2_poll();
    else if (rang) sleep((const void*)rang);
    else if (arch_cycles() - t->cycles > SHORT && process_others_ready()) sleep(t);
    else common_hand_over();
    arch_irq_restore(flags);
    return 0;
}

void disk_rang(volatile int* rang) {
    *rang = 1;
    process_wake_all((const void*)rang);
}
