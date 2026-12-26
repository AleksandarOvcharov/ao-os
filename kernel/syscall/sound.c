/* What programs play, and the beep */
#include "syscall_internal.h"
#include "ksignal.h"
#include "sound.h"
#include "speaker.h"

#define PIECE 128                       /* frames that are copied at once */

/* All of it, if no signal comes: how many went out. */
static uint32_t play(process_t* p, const int16_t* frames, uint32_t count) {
    uint32_t done = 0;
    while (done < count) {
        done += sound_play(&p->sound_at, frames + done * 2, count - done);
        if (done == count) break;
        process_sleep_ticks(2);
        if (signal_interrupted()) break;
    }
    return done;
}

int sys_sound(uint64_t addr, uint32_t count) {
    int16_t piece[PIECE * 2];
    process_t* p = process_get_current();
    if (!sound_ready() || count > 0x7FFFFFFF || !user_buf_ok(addr, (uint64_t)count * 4)) return -1;
    if (!count) {
        while (!sound_heard(p->sound_at) && !signal_interrupted()) process_sleep_ticks(1);
        return 0;
    }
    uint32_t done = 0;
    while (done < count) {
        uint32_t n = count - done < PIECE ? count - done : PIECE;
        if (copy_from_user(piece, addr + (uint64_t)done * 4, n * 4) != 0) return -1;
        uint32_t went = play(p, piece, n);
        done += went;
        if (went < n) break;
    }
    return (int)done;
}

int sys_volume(int volume) {
    if (!sound_ready()) return -1;
    if (volume >= 0) sound_set_volume(volume);
    return sound_volume();
}

/* The speaker inside old computers, or the same square wave as sound. */
int sys_beep(int hz, int hundredths) {
    if (hz < 20 || hz > 20000 || hundredths < 1 || hundredths > 100) return -1;
    if (!sound_ready()) {
        speaker_beep(hz, (uint32_t)hundredths);
        process_sleep_ticks((uint64_t)hundredths);
        return 0;
    }
    int16_t piece[PIECE * 2];
    process_t* p = process_get_current();
    int at = 0;                         /* in the wave, of 48000 */
    for (int left = hundredths * 480; left > 0; left -= PIECE) {
        int n = left < PIECE ? left : PIECE;
        for (int i = 0; i < n; i++, at = (at + hz) % 48000) piece[i * 2] = piece[i * 2 + 1] = at < 24000 ? 8000 : -8000;
        if (play(p, piece, (uint32_t)n) < (uint32_t)n) return 0;
    }
    return sys_sound(0, 0);
}
