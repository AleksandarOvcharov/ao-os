#ifndef AODE_TERMFONT_H
#define AODE_TERMFONT_H

#include <stdint.h>

#define TERM_CELL_W 9
#define TERM_CELL_H 18

/* The letters of include/letters.h, made by tools/termfont.py: two pixels in a byte, 0 (nothing) to 15 */
extern const uint8_t termfont[256][TERM_CELL_W * TERM_CELL_H / 2];
extern const uint8_t textfont[256][8 * 16 / 2];

#endif
