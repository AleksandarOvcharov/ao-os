#ifndef AODE_TERMFONT_H
#define AODE_TERMFONT_H

#include <stdint.h>

#define TERM_CELL_W 9
#define TERM_CELL_H 18

extern const uint8_t termfont[256][TERM_CELL_W * TERM_CELL_H / 2];     /* made by tools/termfont.py */

#endif
