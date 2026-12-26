/* A beep, then two programs that play a tone at the same time. */
#include "ao.h"

static short sound[4800 * 2];

static void play(void) {
    for (int i = 0; i < 4800; i++) sound[i * 2] = sound[i * 2 + 1] = i % 96 < 64 ? 8000 : -8000;
    for (int i = 0; i < 10; i++) if (ao_sound(sound, 4800) != 4800) ao_exit(1);
    ao_exit(ao_sound_wait());
}

void _start(void) {
    int status = 1;
    if (ao_argc() > 1) play();
    if (ao_beep(1000, 50) != 0) ao_exit(1);
    ao_sleep_ticks(50);
    int pids[2] = { ao_spawn("tone.aob x"), ao_spawn("tone.aob x") };
    for (int i = 0; i < 2; i++) if (ao_waitpid(pids[i], &status, 0) != pids[i] || status) ao_exit(1);
    if (ao_sound((const short*)0x1000, 4800) != -1 || ao_sound(sound, 0x7FFFFFFF) != -1) ao_exit(1);     /* memory that is not its own */
    ao_println("tone done");
    ao_exit(0);
}
