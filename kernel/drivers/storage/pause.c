/* Waiting for a disk.
 * shortcut: disks are asked, not listened to, so with others at work one command ends in each tick, 6 MB/s; use the
 * controllers' interrupts when that is too slow. */
#include "disk.h"
#include "entropy.h"
#include "keyboard.h"
#include "process.h"
#include "smp.h"

#define INTERRUPTS 0x200u                       /* in the flags: they were on */
#define SHORT      1000000u                     /* cycles, less than a millisecond: most commands of an SSD end before */

int disk_pause(stopwatch_t* t, int ms) {
    if (stopwatch_ms(t) > ms) return -1;
    uint64_t flags = arch_irq_save();
    if (!(flags & INTERRUPTS)) ps2_poll();
    else if (arch_cycles() - t->cycles > SHORT && process_others_ready()) process_sleep_urgent(t, 1);
    else kernel_hand_over();
    arch_irq_restore(flags);
    return 0;
}
