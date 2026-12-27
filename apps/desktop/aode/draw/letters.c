/* The desktop's own fonts (termfont.h) */
#include "../aode_internal.h"
#include "termfont.h"

void canvas_letters(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    canvas_letters_of(c, x, y, s, fg, NO_COLOR, termfont[0], 0, TERM_CELL_W, TERM_CELL_H);
}

void canvas_clock(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    canvas_letters_of(c, x, y, s, fg, NO_COLOR, clockfont[0], '0', CLOCK_W, CLOCK_H);
}

void canvas_date(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    canvas_letters_of(c, x, y, s, fg, NO_COLOR, datefont[0], ' ', DATE_W, DATE_H);
}
