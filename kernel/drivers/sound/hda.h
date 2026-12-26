#ifndef HDA_H
#define HDA_H

/* Intel High Definition Audio, between the files of the driver: hda.c is the controller on PCI, codec.c the
 * chip behind it that has the outputs, and sound.c mixes what the programs play. */

#include <stdint.h>

#define HDA_STREAM   1                  /* the number under which the controller sends and the outputs listen */
#define HDA_FORMAT   0x0011             /* 48000 times a second, 16 bits, left and right */
#define SOUND_FRAMES 16384u             /* in the ring that is played over and over: a third of a second */
#define SOUND_BYTES  (SOUND_FRAMES * 4)

/* hda.c */
int      hda_start(void);               /* 0 if there is something to play with */
int16_t* hda_ring(void);                /* SOUND_FRAMES times left and right */
uint32_t hda_position(void);            /* the frame that is played now */
void     hda_run(int on);               /* on: from the beginning of the ring */
/* A command of 20 bits for a part (node) of a codec, and its answer; 0xFFFFFFFF if there is none. */
uint32_t hda_command(int codec, int node, uint32_t verb);

/* codec.c */
int  codec_start(int codec);            /* opens the ways to all outputs of this one. 0, or -1: it has none */
void codec_check(void);                 /* once a second: the speakers are silent while headphones are plugged in */

#endif
