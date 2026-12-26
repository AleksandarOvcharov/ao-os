#ifndef SOUND_H
#define SOUND_H

#include <stdint.h>

/* What the programs play, all at once (kernel/drivers/sound/). A frame is two numbers of 16 bits, left and right;
 * 48000 of them are a second. */
int  sound_init(void);                  /* 0 if the computer can play */
int  sound_ready(void);
/* Mixes frames into what will be heard, from *at on or as soon as possible. At most a quarter of a second ahead:
 * how many it took. *at is where the next ones go; whoever plays keeps it, 0 in the beginning. */
uint32_t sound_play(uint64_t* at, const int16_t* frames, uint32_t count);
int  sound_heard(uint64_t at);          /* 1: everything up to there is over */
void sound_tick(void);                  /* from the clock's interrupt */
int  sound_volume(void);                /* 0 to 100 */
void sound_set_volume(int volume);      /* what is less or more becomes 0 or 100 */
void sound_mute(void);                  /* silent, or as loud as before */

#endif
