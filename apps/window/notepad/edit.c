/* What the keys do. */
#include "notepad.h"

/* Puts room for n characters where the selected text was, with the cursor after it. 0: they do not fit. */
static int room(int n) {
    int from = sel_from(), to = sel_to(), more = n - (to - from);
    if (size + more > TEXT_MAX) return 0;
    if (more > 0) for (int i = size - 1; i >= to; i--) text[i + more] = text[i];
    if (more < 0) for (int i = to; i < size; i++) text[i + more] = text[i];
    size += more;
    mark = cursor = from + n;
    dirty = 1;
    return 1;
}

static void insert(const char* s, int n) {
    if (!room(n)) return;
    for (int i = 0; i < n; i++) text[cursor - n + i] = s[i];
}

static void erase(void) {
    if (mark == cursor && cursor) mark--;
    if (mark != cursor) room(0);
}

/* 1 if there was something to copy, and it is copied. */
int copy(void) {
    if (mark == cursor) return 0;
    if (ao_clip_set(text + sel_from(), (uint32_t)(sel_to() - sel_from())) == 0) return 1;
    ui_message("There is not enough memory to copy this.", "OK");
    return 0;
}

static void paste(void) {
    int n = ao_clip_get(0, 0), from = sel_from();
    if (n <= 0) return;
    if (!room(n)) { ui_message("This does not fit: the text would be over 256 KB.", "OK"); return; }
    int got = ao_clip_get(text + from, (uint32_t)n);
    if (got < n) { mark = from + (got > 0 ? got : 0); room(0); }        /* another program copied meanwhile */
}

void edit_key(int key) {
    int shift = key >= AO_KEY_UP + AO_KEY_SHIFT && key <= AO_KEY_DELETE + AO_KEY_SHIFT;
    if (shift) key -= AO_KEY_SHIFT;
    int step = key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN ? rows() - 1 : 1;
    if (key == AO_KEY_UP || key == AO_KEY_DOWN || key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN) {
        int line = line_of(cursor) + (key == AO_KEY_UP || key == AO_KEY_PAGEUP ? -step : step);
        put_cursor(line < 0 ? 0 : line, goal);
        if (!shift) mark = cursor;
        follow();
        return;
    }
    char c = (char)key;
    if (key == AO_KEY_LEFT || key == AO_KEY_RIGHT) {
        int right = key == AO_KEY_RIGHT;
        if (mark != cursor && !shift) cursor = right ? sel_to() : sel_from();
        else if (right ? cursor < size : cursor > 0) cursor += right ? 1 : -1;
        if (!shift) mark = cursor;
    }
    else if (key == AO_KEY_HOME || key == AO_KEY_END) {
        cursor = key == AO_KEY_HOME ? line_start(cursor) : line_end(cursor);
        if (!shift) mark = cursor;
    }
    else if (key == AO_KEY_DELETE) {
        if (mark == cursor && cursor < size) mark++;
        if (mark != cursor) room(0);
    }
    else if (key == UI_CTRL('x')) { if (copy()) room(0); }
    else if (key == UI_CTRL('v')) paste();
    else if (key == '\b') erase();
    else if (key == '\t') insert("    ", 4);
    else if (key == '\n' || cp1251_is_text(key)) insert(&c, 1);
    else return;
    goal = cursor - line_start(cursor);
    follow();
}
