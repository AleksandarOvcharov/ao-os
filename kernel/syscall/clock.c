/* The time of day */
#include "syscall_internal.h"
#include "rtc.h"

_Static_assert(sizeof(ao_time_t) == sizeof(rtc_time_t), "programs get the time as the kernel has it");

int sys_time(uint64_t out) {
    rtc_time_t now;
    if (!user_out_ok(out, sizeof now)) return -1;
    rtc_read(&now);
    memcpy((void*)(uintptr_t)out, &now, sizeof now);
    return 0;
}
