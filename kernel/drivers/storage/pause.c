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

static spinlock_t lock = SPINLOCK(LOCK_DISK);   /* no interrupt comes between the look at `rang` and the sleep */
static uint64_t since, ran;                     /* when a sleep was over, and how long we ran after all of them. USB disks only guess */

/* With the lock, which it gives back. */
static void sleep(const void* what, uint64_t flags) {
    ran += arch_cycles() - since;
    if (ran > TURN) {
        ran = 0;
        spin_unlock(&lock, flags);
        process_yield();
        flags = spin_lock(&lock);
    } else process_sleep_urgent(what, 1, &lock);        /* not longer: an interrupt may get lost */
    since = arch_cycles();                      /* what the others ran is not ours: else we would yield again, and again */
    spin_unlock(&lock, flags);
}

int disk_pause(stopwatch_t* t, int ms, volatile int* rang) {
    if (stopwatch_ms(t) > ms) return -1;
    uint64_t flags = spin_lock(&lock);
    int rung = rang && *rang;
    if (rung) *rang = 0;                        /* it did since the caller looked */
    if (!rung && flags & INTERRUPTS && (rang || (arch_cycles() - t->cycles > SHORT && process_others_ready()))) {
        sleep(rang ? (const void*)rang : t, flags);
        return 0;
    }
    spin_unlock(&lock, flags);
    if (!rung) {
        if (!(flags & INTERRUPTS)) ps2_poll();
        else common_hand_over();
    }
    return 0;
}

void disk_rang(volatile int* rang) {
    uint64_t flags = spin_lock(&lock);
    *rang = 1;
    process_wake_all((const void*)rang);
    spin_unlock(&lock, flags);
}
