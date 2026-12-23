/* Selecting text of the terminal, also in its history. Places are lines of the history and the
 * edges between characters, so nothing is selected while both ends are the same. */
#include "vga.h"
#include "display_internal.h"
#include "entropy.h"

#define WIDTH (TERM_MAX_WIDTH + 1)

static int from, to;                            /* line * WIDTH + column */

static int place(int col, int row) {
    int line = first_visible_line() + (row < 0 ? 0 : row >= term_rows ? term_rows - 1 : row);
    if (line >= TERM_HISTORY) line = TERM_HISTORY - 1;
    return line * WIDTH + (col < 0 ? 0 : col > term_cols ? term_cols : col);
}

static int first(void) { return from < to ? from : to; }
static int last(void) { return from < to ? to : from; }

int terminal_is_selected(int line, int col) {
    int at = line * WIDTH + col;
    return at >= first() && at < last();
}

void terminal_select(int col, int row, int start) {
    to = place(col, row);
    if (start) from = to;
    terminal_render();
}

void terminal_select_none(void) {
    if (from == to) return;
    from = to = 0;
    terminal_render();
}

uint32_t terminal_selected_max(void) {
    return from == to ? 0 : (uint32_t)(last() / WIDTH - first() / WIDTH + 1) * WIDTH;
}

uint32_t terminal_selected(char* out, uint32_t max) {
    uint64_t flags = arch_irq_save();           /* a program may be writing to it */
    uint32_t n = 0;
    int a = first(), b = last();
    for (int line = a / WIDTH; a != b && line <= b / WIDTH; line++) {
        int col = line == a / WIDTH ? a % WIDTH : 0, end = line == b / WIDTH ? b % WIDTH : term_cols;
        int wrapped = end == term_cols && term_buffer[line][term_cols - 1] != ' ';
        while (end > col && term_buffer[line][end - 1] == ' ') end--;   /* it is filled up with spaces */
        for (; col < end && n < max; col++) out[n++] = (unsigned char)term_buffer[line][col] < ' ' ? ' ' : term_buffer[line][col];
        if (line < b / WIDTH && !wrapped && n < max) out[n++] = '\n';
    }
    arch_irq_restore(flags);
    return n;
}
