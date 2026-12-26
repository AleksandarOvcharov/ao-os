#ifndef AO_SOUND_H
#define AO_SOUND_H

/* Sound: 48000 frames a second, each of two numbers of 16 bits, left and right */

#include "ao/base.h"

#define AO_SOUND_RATE 48000

/* Plays frames after those that the program gave before, together with what other programs play. Returns when all but
 * the last quarter of a second was heard: so a program that goes on giving them has no gaps. How many it took (fewer
 * if a signal came), or -1 if the computer has no sound. */
static inline int ao_sound(const short* frames, uint32_t count) {
    return syscall(SYS_SOUND, (uintptr_t)frames, count, 0);
}

/* Waits until everything was heard. 0, or -1 without sound. */
static inline int ao_sound_wait(void) { return syscall(SYS_SOUND, 0, 0, 0); }

/* The volume of the computer, 0 to 100, after it was set to this; -1 only asks. -1 if there is no sound. */
static inline int ao_volume(int volume) { return syscall(SYS_VOLUME, (uint64_t)(long)volume, 0, 0); }

#endif
