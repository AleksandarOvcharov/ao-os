/* The time of day */
#include "syscall_internal.h"
#include "rtc.h"

_Static_assert(sizeof(ao_time_t) == sizeof(rtc_time_t), "programs get the time as the kernel has it");

int sys_time(uint64_t out) {
    rtc_time_t now;
    rtc_read(&now);
    return copy_to_user(out, &now, sizeof now);
}
