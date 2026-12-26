/* The text, and places in it. */
#include "notepad.h"

char text[TEXT_MAX + 1];
int size, cursor, dirty, mark, top, left, goal;

int rows(void) { int n = (ui_h - TOP - 2 * PAD) / 16; return n > 0 ? n : 1; }
int cols(void) { int n = (ui_w - 2 * PAD) / 8; return n > 255 ? 255 : (n > 0 ? n : 1); }

int line_start(int p) { while (p > 0 && text[p - 1] != '\n') p--; return p; }
int line_end(int p) { while (p < size && text[p] != '\n') p++; return p; }

int sel_from(void) { return mark < cursor ? mark : cursor; }
int sel_to(void) { return mark < cursor ? cursor : mark; }

/* Where line n starts; the last line if there are not that many. */
int start_of(int n) {
    int p = 0;
    while (n-- > 0) {
        int e = line_end(p);
        if (e == size) break;
        p = e + 1;
    }
    return p;
}

int line_of(int p) {
    int n = 0;
    for (int i = 0; i < p; i++) n += text[i] == '\n';
    return n;
}

int column(int p) { int start = line_start(p); return utf8_count(text + start, p - start); }

void put_cursor(int line, int col) {
    int p = start_of(line);
    cursor = p + utf8_bytes(text + p, line_end(p) - p, col);
}

/* Scrolls until the cursor can be seen. */
void follow(void) {
    int line = line_of(cursor), col = column(cursor);
    if (line < top) top = line;
    if (line >= top + rows()) top = line - rows() + 1;
    if (col < left) left = col;
    if (col >= left + cols()) left = col - cols() + 1;
}
