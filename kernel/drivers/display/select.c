/* Selecting text of the terminal, also in its history. Places are lines of the history and the
 * edges between characters, so nothing is selected while both ends are the same. */
#include "vga.h"
#include "utf8.h"
#include "display_internal.h"
#include "entropy.h"

static int place(const terminal_t* t, int col, int row) {
    int line = first_visible_line(t) + (row < 0 ? 0 : row >= t->rows ? t->rows - 1 : row);
    if (line >= TERM_HISTORY) line = TERM_HISTORY - 1;
    return line * (t->stride + 1) + (col < 0 ? 0 : col > t->cols ? t->cols : col);
}

static int first(const terminal_t* t) { return t->select_from < t->select_to ? t->select_from : t->select_to; }
static int last(const terminal_t* t) { return t->select_from < t->select_to ? t->select_to : t->select_from; }

int terminal_is_selected(const terminal_t* t, int line, int col) {
    int at = line * (t->stride + 1) + col;
    return at >= first(t) && at < last(t);
}

void terminal_select(terminal_t* t, int col, int row, int start) {
    t->select_to = place(t, col, row);
    if (start) t->select_from = t->select_to;
    render(t);
}

void terminal_select_none(terminal_t* t) {
    if (t->select_from == t->select_to) return;
    t->select_from = t->select_to = 0;
    render(t);
}

uint32_t terminal_selected_max(const terminal_t* t) {
    int width = t->stride + 1;
    return t->select_from == t->select_to ? 0 : (uint32_t)((last(t) / width - first(t) / width + 1) * width) * 3;        /* bytes of a character up to U+FFFF */
}

uint32_t terminal_selected(const terminal_t* t, char* out, uint32_t max) {
    uint64_t flags = arch_irq_save();           /* a program may be writing to it */
    uint32_t n = 0;
    int a = first(t), b = last(t), width = t->stride + 1;
    for (int line = a / width; a != b && line <= b / width; line++) {
        const uint16_t* text = t->text + line * t->stride;
        int col = line == a / width ? a % width : 0, end = line == b / width ? b % width : t->cols;
        int wrapped = end == t->cols && text[t->cols - 1] != ' ';
        while (end > col && text[end - 1] == ' ') end--;        /* it is filled up with spaces */
        for (; col < end && n + 3 <= max; col++) n += (uint32_t)utf8_put(text[col] < ' ' ? ' ' : text[col], out + n);
        if (line < b / width && !wrapped && n < max) out[n++] = '\n';
    }
    arch_irq_restore(flags);
    return n;
}
