/* Sleeping until another thread says that a word of memory has changed. The word is known by where it
 * lies in the computer's memory. */
#include "../process/process_internal.h"
#include "thread.h"

static spinlock_t words = SPINLOCK(LOCK_WORDS);        /* nobody wakes between the look at a word and the sleep */

static uint64_t place_of(uint64_t addr) {
    if (addr % 4 || process_touch(addr, 4) != 0) return 0;
    return vmm_get_physical_in(process_get_current()->cr3, addr);
}

int thread_wait_word(uint64_t addr, uint32_t value, uint64_t ticks) {
    process_t* p = process_get_current();
    uint64_t there = place_of(addr), space = spin_lock(&p->space);
    uint64_t place = there ? vmm_get_physical_in(p->cr3, addr) : 0;     /* again: another thread may have given it away */
    uint64_t flags = spin_lock(&words);
    int result = !place ? -1 : *(volatile uint32_t*)(uintptr_t)place != value;
    spin_unlock(&p->space, flags);
    if (result == 0 && process_wait_on_for((const void*)(uintptr_t)place, ticks, &words) != 0) result = -2;
    spin_unlock(&words, space);
    signal_interrupted();
    return result;
}

int thread_wake_word(uint64_t addr, int count) {
    uint64_t place = place_of(addr);
    if (!place) return -1;
    uint64_t flags = spin_lock(&words);
    int woken = process_wake((const void*)(uintptr_t)place, count);
    spin_unlock(&words, flags);
    return woken;
}
