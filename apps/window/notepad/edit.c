/* What the keys do. */
#include "notepad.h"

#define CHANGES 256

typedef struct { int at, removed, added, typed; } change_t;     /* typed: letter after letter, undone together */
static change_t changes[CHANGES];
static int nchanges, removed_len;
static char removed_text[TEXT_MAX];         /* what the changes took away, one after the other */

void forget_changes(void) { nchanges = removed_len = 0; }

static void forget_oldest(void) {
    int n = changes[0].removed;
    for (int i = n; i < removed_len; i++) removed_text[i - n] = removed_text[i];
    removed_len -= n;
    nchanges--;
    for (int i = 0; i < nchanges; i++) changes[i] = changes[i + 1];
}

/* Before the text between from and to makes room for n bytes. s: what somebody types, or 0. */
static void remember(int from, int to, int n, const char* s) {
    change_t* last = nchanges ? &changes[nchanges - 1] : 0;
    uint32_t u;
    int typed = s && from == to && n && *s != '\n' && utf8_next(s, n, &u) == n;
    if (typed && *s != ' ' && last && last->typed && last->at + last->added == from) { last->added += n; return; }
    while (nchanges && (nchanges == CHANGES || removed_len + to - from > TEXT_MAX)) forget_oldest();
    changes[nchanges++] = (change_t){ from, to - from, n, typed };
    for (int i = from; i < to; i++) removed_text[removed_len++] = text[i];
}

/* Puts room for n bytes where the selected text was, with the cursor after it. */
static void make_room(int n) {
    int from = sel_from(), to = sel_to(), more = n - (to - from);
    if (more > 0) for (int i = size - 1; i >= to; i--) text[i + more] = text[i];
    if (more < 0) for (int i = to; i < size; i++) text[i + more] = text[i];
    size += more;
    mark = cursor = from + n;
    dirty = 1;
}

/* The same, to be undone later. 0: they do not fit. */
static int room(int n, const char* s) {
    if (size + n - (sel_to() - sel_from()) > TEXT_MAX) return 0;
    remember(sel_from(), sel_to(), n, s);
    make_room(n);
    return 1;
}

static void undo(void) {
    if (!nchanges) return;
    change_t c = changes[--nchanges];
    removed_len -= c.removed;
    mark = c.at;
    cursor = c.at + c.added;
    make_room(c.removed);
    for (int i = 0; i < c.removed; i++) text[c.at + i] = removed_text[removed_len + i];
}

static void insert(const char* s, int n) {
    if (!room(n, s)) return;
    for (int i = 0; i < n; i++) text[cursor - n + i] = s[i];
}

static void erase(void) {
    if (mark == cursor && cursor) mark -= utf8_before(text, cursor);
    if (mark != cursor) room(0, 0);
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
    if (!room(n, 0)) { ui_message("This does not fit: the text would be over 512 KB.", "OK"); return; }
    int got = ao_clip_get(text + from, (uint32_t)n);
    if (got < n) { mark = from + (got > 0 ? got : 0); room(0, 0); }     /* another program copied meanwhile */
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
    char c[UTF8_MAX];
    uint32_t u;
    int here = cursor < size ? utf8_next(text + cursor, size - cursor, &u) : 0;       /* the character after the cursor */
    if (key == AO_KEY_LEFT || key == AO_KEY_RIGHT) {
        int right = key == AO_KEY_RIGHT;
        if (mark != cursor && !shift) cursor = right ? sel_to() : sel_from();
        else if (right) cursor += here;
        else if (cursor) cursor -= utf8_before(text, cursor);
        if (!shift) mark = cursor;
    }
    else if (key == AO_KEY_HOME || key == AO_KEY_END) {
        cursor = key == AO_KEY_HOME ? line_start(cursor) : line_end(cursor);
        if (!shift) mark = cursor;
    }
    else if (key == AO_KEY_DELETE) {
        if (mark == cursor) mark += here;
        if (mark != cursor) room(0, 0);
    }
    else if (key == UI_CTRL('x')) { if (copy()) room(0, 0); }
    else if (key == UI_CTRL('z')) undo();
    else if (key == UI_CTRL('v')) paste();
    else if (key == '\b') erase();
    else if (key == '\t') insert("    ", 4);
    else if (key == '\n' || utf8_is_text((uint32_t)key)) insert(c, utf8_put((uint32_t)key, c));
    else return;
    goal = column(cursor);
    follow();
}
