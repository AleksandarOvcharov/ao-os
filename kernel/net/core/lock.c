/* The network's lock (net.h): a spinlock that its processor may take again, because what comes in is answered at once. */
#include "net_internal.h"
#include "entropy.h"
#include "smp.h"

static spinlock_t lock = SPINLOCK(LOCK_NET);
static volatile int owner = -1;
static int depth;

uint64_t net_lock(void) {
    uint64_t flags = arch_irq_save();
    if (owner != cpu_id()) {
        spin_lock(&lock);
        owner = cpu_id();
    }
    depth++;
    return flags;
}

void net_unlock(uint64_t flags) {
    if (--depth) { arch_irq_restore(flags); return; }
    owner = -1;
    spin_unlock(&lock, flags);
}

int net_in_poll(void) {
    uint64_t flags = arch_irq_save();
    int mine = owner == cpu_id();
    arch_irq_restore(flags);
    return mine;
}
