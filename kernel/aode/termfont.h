#ifndef AODE_TERMFONT_H
#define AODE_TERMFONT_H

#include <stdint.h>

#define TERM_CELL_W 9
#define TERM_CELL_H 18

/* The letters of include/letters.h, made by tools/termfont.py: two pixels in a byte, 0 (nothing) to 15 */
extern const uint8_t termfont[256][TERM_CELL_W * TERM_CELL_H / 2];
extern const uint8_t textfont[256][8 * 16 / 2];

/* bigfont.c: 0 to 9 and :, and the letters from the space to ~ */
#define CLOCK_W 70
#define CLOCK_H 88
#define DATE_W  16
#define DATE_H  32
extern const uint8_t clockfont[11][CLOCK_W * CLOCK_H / 2];
extern const uint8_t datefont[95][DATE_W * DATE_H / 2];

#endif
