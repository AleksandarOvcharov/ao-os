/* The editor's text: its rows on the screen, the cursor and what the keys do */
#include "editor_internal.h"
#include "cp1251.h"
#include "keyboard.h"

int edit_cell(char c, int col) { return c == '\t' ? 4 - col % 4 : 1; }

static int line_start(const editor_t* e, int p) { while (p > 0 && e->text[p - 1] != '\n') p--; return p; }
static int line_end(const editor_t* e, int p) { while (p < e->size && e->text[p] != '\n') p++; return p; }

int edit_next_row(const editor_t* e, int row) {
    for (int p = row, col = 0; p < e->size; ) {
        if (e->text[p] == '\n') return p + 1;
        col += edit_cell(e->text[p++], col);
        if (col >= e->cols) return p;
    }
    return -1;
}

int edit_row(const editor_t* e, int p) {
    int row = line_start(e, p);
    for (int next; (next = edit_next_row(e, row)) >= 0 && next <= p; ) row = next;
    return row;
}

int edit_column(const editor_t* e, int p) {
    int col = 0;
    for (int i = edit_row(e, p); i < p; i++) col += edit_cell(e->text[i], col);
    return col;
}

static void move_rows(editor_t* e, int n) {
    int row = edit_row(e, e->cursor);
    for (; n < 0 && row > 0; n++) row = edit_row(e, row - 1);
    for (int next; n > 0 && (next = edit_next_row(e, row)) >= 0; n--) row = next;
    int next = edit_next_row(e, row), last = next < 0 ? e->size : next - 1;
    int p = row;
    for (int col = 0; p < last && (col += edit_cell(e->text[p], col)) <= e->goal; ) p++;
    e->cursor = p;
}

static int insert(editor_t* e, char c) {
    if (e->size >= EDITOR_BUFFER_SIZE - 1) return 0;
    for (int i = e->size++; i > e->cursor; i--) e->text[i] = e->text[i - 1];
    e->text[e->cursor++] = c;
    return 1;
}

/* Takes out the character at the cursor. */
static int take(editor_t* e) {
    if (e->cursor >= e->size) return 0;
    e->size--;
    for (int i = e->cursor; i < e->size; i++) e->text[i] = e->text[i + 1];
    return 1;
}

int edit_key(editor_t* e, unsigned char key, int rows) {
    int changed = 0;
    switch (key) {
        case KEY_UP: move_rows(e, -1); return 0;
        case KEY_DOWN: move_rows(e, 1); return 0;
        case KEY_PAGEUP: move_rows(e, 1 - rows); return 0;
        case KEY_PAGEDOWN: move_rows(e, rows - 1); return 0;
        case KEY_LEFT: if (e->cursor > 0) e->cursor--; break;
        case KEY_RIGHT: if (e->cursor < e->size) e->cursor++; break;
        case KEY_HOME: e->cursor = line_start(e, e->cursor); break;
        case KEY_END: e->cursor = line_end(e, e->cursor); break;
        case KEY_DELETE: changed = take(e); break;
        case '\b': if (e->cursor > 0) { e->cursor--; changed = take(e); } break;
        default: if (key == '\n' || cp1251_is_text(key)) changed = insert(e, (char)key);
    }
    e->goal = edit_column(e, e->cursor);
    return changed;
}

void edit_follow(editor_t* e, int rows) {
    int row = edit_row(e, e->cursor), below = 0;
    if (row < e->top) e->top = row;
    for (int p = e->top; p >= 0 && p < row; p = edit_next_row(e, p)) below++;
    for (; below >= rows; below--) e->top = edit_next_row(e, e->top);
}
