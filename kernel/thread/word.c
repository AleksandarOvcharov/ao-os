/* Sleeping until another thread says that a word of memory has changed. The word is known by where it
 * lies in the computer's memory. */
#include "../process/process_internal.h"
#include "entropy.h"
#include "thread.h"

static uint64_t place_of(uint64_t addr) {
    if (addr % 4 || process_touch(addr, 4) != 0) return 0;
    return vmm_get_physical_in(process_get_current()->cr3, addr);
}

int thread_wait_word(uint64_t addr, uint32_t value, uint64_t ticks) {
    uint64_t flags = arch_irq_save();       /* nobody can change it and wake us between the look and the sleep */
    uint64_t place = place_of(addr);
    int result = !place ? -1 : *(volatile uint32_t*)(uintptr_t)place != value;
    if (result == 0 && process_wait_on_for((const void*)(uintptr_t)place, ticks, 0) != 0) result = -2;
    arch_irq_restore(flags);
    signal_interrupted();
    return result;
}

int thread_wake_word(uint64_t addr, int count) {
    uint64_t flags = arch_irq_save();
    uint64_t place = place_of(addr);
    int woken = place ? process_wake((const void*)(uintptr_t)place, count) : -1;
    arch_irq_restore(flags);
    return woken;
}
