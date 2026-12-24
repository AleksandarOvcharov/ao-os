/* The time of day and the beep */
#include "syscall_internal.h"
#include "rtc.h"
#include "speaker.h"

_Static_assert(sizeof(ao_time_t) == sizeof(rtc_time_t), "programs get the time as the kernel has it");

int sys_time(uint64_t out) {
    rtc_time_t now;
    if (!user_out_ok(out, sizeof now)) return -1;
    rtc_read(&now);
    memcpy((void*)(uintptr_t)out, &now, sizeof now);
    return 0;
}

int sys_beep(int hz, int hundredths) {
    if (hz < 20 || hz > 20000 || hundredths < 1 || hundredths > 100) return -1;
    speaker_beep(hz, (uint32_t)hundredths);
    process_sleep_ticks((uint64_t)hundredths);
    return 0;
}
