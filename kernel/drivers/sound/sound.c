/* Mixes what the programs play into the ring that the controller reads, and stops it when there is nothing. */
#include "sound.h"
#include "entropy.h"
#include "hda.h"
#include "klog.h"
#include "string.h"
#include "timer.h"

#define SOON   (48000 / 50)             /* the controller has already fetched what comes sooner */
#define FIRST  4096                     /* silence after a start: amplifiers wake up, and QEMU loses the first 2048 */
#define AHEAD  (48000 / 4)
#define AFTER  (48000 / 10)             /* the last sound is still on its way when it was fetched */

/* In frames since the start of the system. The frame n is at n % SOUND_FRAMES in the ring. */
static uint64_t played, end;            /* end: of all that was mixed in */
static uint32_t last;                   /* the controller's position when played was right */
static int running, volume = 70;

int sound_init(void) {
    if (hda_start() != 0) return -1;
    klog_info("Sound: ready");
    return 0;
}

int sound_ready(void) { return hda_ring() != 0; }

/* What was played becomes silence, for the next time around. */
static void follow(void) {
    int16_t* ring = hda_ring();
    uint32_t now = hda_position();
    if ((now - last) % SOUND_FRAMES > SOUND_FRAMES / 2) return;         /* a step back: some controllers do that */
    for (; last != now; last = (last + 1) % SOUND_FRAMES, played++) ring[last * 2] = ring[last * 2 + 1] = 0;
}

static void start(void) {
    memset(hda_ring(), 0, SOUND_BYTES);
    played = (played + SOUND_FRAMES - 1) / SOUND_FRAMES * SOUND_FRAMES;
    last = 0;
    hda_run(1);
    running = 1;
}

static int16_t mix(int a, int b) {
    int sum = a + b * (volume * volume) / 10000;        /* half the number sounds like half as loud */
    return (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
}

uint32_t sound_play(uint64_t* at, const int16_t* frames, uint32_t count) {
    int16_t* ring = hda_ring();
    uint64_t flags = arch_irq_save();
    uint64_t first = running ? SOON : FIRST;
    if (running) follow();
    else start();
    first += played;
    if (*at < first) *at = first;
    uint32_t room = (uint32_t)(played + AHEAD - *at);
    if (count > room) count = room;
    for (uint32_t i = 0; i < count; i++, (*at)++)
        for (int side = 0; side < 2; side++) {
            int16_t* s = &ring[*at % SOUND_FRAMES * 2 + side];
            *s = mix(*s, frames[i * 2 + side]);
        }
    if (*at > end) end = *at;
    arch_irq_restore(flags);
    return count;
}

int sound_heard(uint64_t at) { return !running || played >= at; }

void sound_tick(void) {
    if (!running) return;
    follow();
    if (timer_get_ticks() % TIMER_HZ == 0) codec_check();
    if (played < end + AFTER) return;
    hda_run(0);
    running = 0;
}

int sound_volume(void) { return volume; }
void sound_set_volume(int now) { volume = now < 0 ? 0 : now > 100 ? 100 : now; }

void sound_mute(void) {
    static int before;
    if (volume) { before = volume; volume = 0; }
    else volume = before ? before : 50;
}
