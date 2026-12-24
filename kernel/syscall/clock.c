/* The time of day and the beep */
#include "syscall_internal.h"
#include "process.h"
#include "rtc.h"
#include "speaker.h"

int sys_time(uint64_t out) {
    if (!user_out_ok(out, sizeof(rtc_time_t))) return -1;
    rtc_read((rtc_time_t*)(uintptr_t)out);
    return 0;
}

int sys_beep(int hz, int hundredths) {
    if (hz < 20 || hz > 20000 || hundredths < 1 || hundredths > 100) return -1;
    speaker_on(hz);
    process_sleep_ticks((uint64_t)hundredths);
    speaker_off();
    return 0;
}
