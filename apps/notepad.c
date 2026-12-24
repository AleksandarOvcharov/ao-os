/* notepad.aob [file]: a text editor. Ctrl+N: new, Ctrl+O: open, Ctrl+S: save, Ctrl+Q: quit.
 * Shift with the arrows or the mouse selects; Ctrl+A: all. Ctrl+C, X, V: copy, cut, paste. Ctrl+Z: undo.
 * Ctrl+F: find, Ctrl+G: the next one. */
#include "aoui.h"

#define TEXT_MAX (256 * 1024)       /* the largest file on a live system */
#define TOP 58                      /* the buttons and the file's name */
#define PAD 4

static char text[TEXT_MAX + 1];
static int size, cursor, dirty;
static int mark = -1;               /* the selection is between here and the cursor; -1: none */
static char file_text[TEXT_MAX];    /* the text as the file has it */
static int as_is;                   /* the file is not UTF-8 or has characters without a letter: its bytes stay */
static int top, left;               /* the first line and column shown */
static int goal;                    /* the column Up and Down try to keep */
static char name[256];
static ui_button_t buttons[5];
static int nbuttons;

static int rows(void) { int n = (ui_h - TOP - 2 * PAD) / 16; return n > 0 ? n : 1; }
static int cols(void) { int n = (ui_w - 2 * PAD) / 8; return n > 255 ? 255 : (n > 0 ? n : 1); }

/* ── Places in the text ─────────────────────────────────────────────────── */

static int line_start(int p) { while (p > 0 && text[p - 1] != '\n') p--; return p; }
static int line_end(int p) { while (p < size && text[p] != '\n') p++; return p; }

/* Where line n starts; the last line if there are not that many. */
static int start_of(int n) {
    int p = 0;
    while (n-- > 0) {
        int e = line_end(p);
        if (e == size) break;
        p = e + 1;
    }
    return p;
}

static int line_of(int p) {
    int n = 0;
    for (int i = 0; i < p; i++) n += text[i] == '\n';
    return n;
}

static void put_cursor(int line, int col) {
    int p = start_of(line), e = line_end(p);
    cursor = col > e - p ? e : p + col;
}

/* Scrolls until the cursor can be seen. */
static void follow(void) {
    int line = line_of(cursor), col = cursor - line_start(cursor);
    if (line < top) top = line;
    if (line >= top + rows()) top = line - rows() + 1;
    if (col < left) left = col;
    if (col >= left + cols()) left = col - cols() + 1;
}

/* 1 and where the selection starts and ends, if there is one. */
static int selection(int* from, int* to) {
    if (mark < 0 || mark == cursor) return 0;
    *from = mark < cursor ? mark : cursor;
    *to = mark < cursor ? cursor : mark;
    return 1;
}

/* ── Drawing ────────────────────────────────────────────────────────────── */

static void draw(void) {
    char title[260];
    int area = ui_h - TOP;
    ao_strcpy(title, dirty ? "* " : "");
    ao_strcpy(title + ao_strlen(title), name[0] ? name : "(no name)");
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, title, (ui_w - 16) / 8, UI_TEXT, UI_FACE);
    char place[32] = "Line ";
    ao_itoa(line_of(cursor) + 1, place + 5);
    ao_strcpy(place + ao_strlen(place), ", ");
    ao_itoa(cursor - line_start(cursor) + 1, place + ao_strlen(place));
    ao_draw_text(ui_w - 8 - 8 * (int)ao_strlen(place), 36, place, UI_TEXT, UI_FACE);

    int right = PAD + cols() * 8, bottom = PAD + rows() * 16;
    ao_fill_rect(0, TOP, ui_w, PAD, UI_PAPER);
    ao_fill_rect(0, TOP, PAD, area, UI_PAPER);
    ao_fill_rect(right, TOP, ui_w - right, area, UI_PAPER);
    ao_fill_rect(0, TOP + bottom, ui_w, area - bottom, UI_PAPER);

    int from = 0, to = 0, chosen = selection(&from, &to);
    int p = start_of(top), more = line_of(p) == top;    /* nothing if the text ends above */
    for (int y = 0; y < rows(); y++) {
        char line[256];
        int n = 0, e = more ? line_end(p) : p, py = TOP + PAD + y * 16;
        for (int i = p + left; more && i < e && n < cols(); i++) line[n++] = (unsigned char)text[i] < ' ' ? ' ' : text[i];
        line[n] = '\0';
        ui_text(PAD, py, line, cols(), UI_TEXT, UI_PAPER);
        int a = from - p - left, b = to - p - left;             /* the part of the row that is selected */
        if (a < 0) a = 0;
        if (b > n) b = n;
        if (chosen && more && a < b) {
            line[b] = '\0';
            ao_draw_text(PAD + a * 8, py, line + a, UI_SELECT_TEXT, UI_SELECT);
        }
        int col = cursor - p - left;
        if (more && cursor >= p && cursor <= e && col >= 0 && col < cols()) ao_fill_rect(PAD + col * 8, py, 2, 16, UI_TEXT);
        more = more && e < size;
        p = e + 1;
    }
}

/* ── Undo ───────────────────────────────────────────────────────────────── */

typedef struct { int at, removed, added, typed; } change_t;     /* typed: letter after letter, undone together */
static change_t changes[256];
static int nchanges, removed_len;
static char removed_text[TEXT_MAX];         /* what the changes took away, one after the other */

static void forget_oldest(void) {
    int n = changes[0].removed;
    for (int i = n; i < removed_len; i++) removed_text[i - n] = removed_text[i];
    removed_len -= n;
    nchanges--;
    for (int i = 0; i < nchanges; i++) changes[i] = changes[i + 1];
}

/* Before the text between from and to goes away and n characters take its place. */
static void remember(int from, int to, const char* s, int n) {
    change_t* last = nchanges ? &changes[nchanges - 1] : 0;
    int typed = from == to && n == 1 && *s != '\n';
    if (typed && *s != ' ' && last && last->typed && last->at + last->added == from) { last->added++; return; }
    while (nchanges && (nchanges == 256 || removed_len + to - from > TEXT_MAX)) forget_oldest();
    changes[nchanges++] = (change_t){ from, to - from, n, typed };
    for (int i = from; i < to; i++) removed_text[removed_len++] = text[i];
}

/* n characters of s instead of those between from and to. */
static void put(int from, int to, const char* s, int n) {
    int by = n - (to - from);
    if (by > 0) for (int i = size - 1; i >= to; i--) text[i + by] = text[i];
    if (by < 0) for (int i = to; i < size; i++) text[i + by] = text[i];
    for (int i = 0; i < n; i++) text[from + i] = s[i];
    size += by;
    cursor = from + n;
    mark = -1;
    dirty = 1;
}

static void undo(void) {
    if (!nchanges) return;
    change_t c = changes[--nchanges];
    removed_len -= c.removed;
    put(c.at, c.at + c.added, removed_text + removed_len, c.removed);
}

/* ── Files ──────────────────────────────────────────────────────────────── */

static void empty(void) {
    size = cursor = top = left = goal = dirty = as_is = 0;
    nchanges = removed_len = 0;
    mark = -1;
    text[0] = name[0] = '\0';
}

/* UTF-8 to letters, in place: they are never longer. */
static void read_letters(void) {
    const char* end = text + size;
    for (const char* p = text; p < end; ) {
        int code = utf8_get(&p, end);
        if (code < 0 || !letter_of(code)) { as_is = 1; return; }
    }
    int n = 0;
    for (const char* p = text; p < end; ) text[n++] = (char)letter_of(utf8_get(&p, end));
    size = n;
}

/* How many bytes the file will have, or -1: too many. */
static int write_letters(void) {
    int n = 0;
    for (int i = 0; i < size; i++) {
        char bytes[3] = { text[i] };
        int k = as_is ? 1 : utf8_put(bytes, letter_code((unsigned char)text[i]));
        if (n + k > TEXT_MAX) return -1;
        for (int j = 0; j < k; j++) file_text[n++] = bytes[j];
    }
    return n;
}

static void load(const char* file) {
    int fd = ao_open(file), n = 0, got;
    if (fd < 0) { ui_message("The file cannot be opened.", "OK"); return; }
    empty();
    while (n <= TEXT_MAX && (got = ao_read(fd, text + n, (uint32_t)(TEXT_MAX + 1 - n))) > 0) n += got;
    ao_close(fd);
    const char* why = n > TEXT_MAX ? "The file is too big (over 256 KB)." : 0;
    for (int i = 0; i < n && !why; i++) if (!text[i]) why = "This is not a text file.";
    if (why) { ui_message(why, "OK"); return; }
    size = n;
    read_letters();
    ao_strcpy(name, file);
}

/* 1 if the text is in the file now. */
static int save(int ask_name) {
    char file[256];
    ao_strcpy(file, name);
    if (ask_name || !name[0]) {
        if (!ui_ask("Save as:", file, sizeof file)) return 0;
        for (const char* p = file; *p; p++)
            if ((unsigned char)*p >= 0x80) { ui_message("Names of files have only Latin letters.\nAlt+Shift changes the keyboard.", "OK"); return 0; }
        int fd = ao_strcmp(file, name) != 0 ? ao_open(file) : -1;
        if (fd >= 0) {
            ao_close(fd);
            if (ui_message("This file exists. Replace it?", "Yes|No") != 0) return 0;
        }
    }
    int bytes = write_letters();
    if (bytes < 0) { ui_message("The text is too big for a file (over 256 KB).", "OK"); return 0; }
    if (ao_write_file(file, file_text, (uint32_t)bytes) != 0) { ui_message("The file could not be saved.\nThe text is still here.", "OK"); return 0; }
    ao_strcpy(name, file);
    dirty = 0;
    return 1;
}

/* 1 if the text may go: it is saved, or the user does not want it. */
static int may_lose(void) {
    if (!dirty) return 1;
    int answer = ui_message("Save the changes?", "Yes|No|Cancel");
    return answer == 1 || (answer == 0 && save(0));
}

/* ── Editing ────────────────────────────────────────────────────────────── */

/* In place of the selection, or at the cursor. */
static void insert(const char* s, int n) {
    int from = cursor, to = cursor;
    selection(&from, &to);
    if (size - (to - from) + n > TEXT_MAX) { ui_message("The text would be too big (over 256 KB).", "OK"); return; }
    remember(from, to, s, n);
    put(from, to, s, n);
}

/* The selection, or the character before (-1) or after (1) the cursor. */
static void erase(int side) {
    int from = side < 0 ? cursor - 1 : cursor, to = from + 1;
    if (!selection(&from, &to) && (from < 0 || to > size)) return;
    remember(from, to, "", 0);
    put(from, to, "", 0);
}

static int copy(void) {
    int from, to;
    if (!selection(&from, &to)) return 0;
    if (ao_clip_set(text + from, (uint32_t)(to - from)) == 0) return 1;
    ui_message("This is too much to copy (over 64 KB).", "OK");
    return 0;
}

static void paste(void) {
    static char clip[AO_CLIP_MAX];
    int n = ao_clip_get(clip, sizeof clip);
    for (int i = 0; i < n; i++) if ((unsigned char)clip[i] < ' ' && clip[i] != '\n') clip[i] = ' ';
    if (n > 0) insert(clip, n);
}

/* ── Find ───────────────────────────────────────────────────────────────── */

static char wanted[64];

static int small(char c) {              /* capitals count as the small letters */
    unsigned char u = (unsigned char)c;
    return (u >= 'A' && u <= 'Z') || (u >= 0xC0 && u < 0xE0) ? u + 32 : u;
}

static int found_at(int p) {
    int n = 0;
    while (wanted[n] && p + n < size && small(text[p + n]) == small(wanted[n])) n++;
    return !wanted[n];
}

/* Selects the next place after the cursor, or from the start again. */
static void find_next(void) {
    if (!wanted[0]) return;
    for (int i = 0; i <= size; i++) {
        int p = (cursor + i) % (size + 1);
        if (!found_at(p)) continue;
        mark = p;
        cursor = p + (int)ao_strlen(wanted);
        goal = cursor - line_start(cursor);
        follow();
        return;
    }
    ui_message("It is not in the text.", "OK");
}

static void find(void) {
    int from, to;
    wanted[0] = '\0';
    if (selection(&from, &to) && to - from < (int)sizeof wanted && line_of(from) == line_of(to)) {
        for (int i = from; i < to; i++) wanted[i - from] = text[i];
        wanted[to - from] = '\0';
    }
    if (ui_ask("Find:", wanted, sizeof wanted)) find_next();
}

/* ── Keys ───────────────────────────────────────────────────────────────── */

static void edit_key(int key) {
    int shift = key >= AO_KEY_UP + AO_KEY_SHIFT && key <= AO_KEY_END + AO_KEY_SHIFT, from = 0, to = 0;
    if (shift) key -= AO_KEY_SHIFT;
    int moves = (key >= AO_KEY_UP && key <= AO_KEY_PAGEDOWN) || key == AO_KEY_HOME || key == AO_KEY_END;
    int had = selection(&from, &to);
    if (shift && mark < 0) mark = cursor;
    if ((moves && !shift) || key == 27) mark = -1;

    int step = key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN ? rows() - 1 : 1;
    if (key == AO_KEY_UP || key == AO_KEY_DOWN || key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN) {
        int line = line_of(cursor) + (key == AO_KEY_UP || key == AO_KEY_PAGEUP ? -step : step);
        put_cursor(line < 0 ? 0 : line, goal);
        follow();
        return;
    }
    char c = (char)key;
    if (key == AO_KEY_LEFT && had && !shift) cursor = from;
    else if (key == AO_KEY_RIGHT && had && !shift) cursor = to;
    else if (key == AO_KEY_LEFT) { if (cursor > 0) cursor--; }
    else if (key == AO_KEY_RIGHT) { if (cursor < size) cursor++; }
    else if (key == AO_KEY_HOME) cursor = line_start(cursor);
    else if (key == AO_KEY_END) cursor = line_end(cursor);
    else if (key == '\b') erase(-1);
    else if (key == AO_KEY_DELETE) erase(1);
    else if (key == UI_CTRL('a')) { mark = 0; cursor = size; }
    else if (key == UI_CTRL('c')) copy();
    else if (key == UI_CTRL('x')) { if (copy()) erase(1); }
    else if (key == UI_CTRL('v')) paste();
    else if (key == UI_CTRL('z')) undo();
    else if (key == '\t') insert("    ", 4);
    else if (key == '\n' || letter_key(key)) insert(&c, 1);
    else return;
    goal = cursor - line_start(cursor);
    follow();
}

/* The pointer in the text: a press puts the cursor there, moves with the button held select. */
static void edit_mouse(const ao_mouse_event_t* m) {
    int y = m->y - TOP - PAD, line = top + (y < 0 ? -1 : y / 16), col = left + (m->x - PAD + 4) / 8;
    put_cursor(line < 0 ? 0 : line, col < 0 ? 0 : col);
    if (m->type == AO_MOUSE_PRESSED) mark = cursor;
    ui_moves = m->type != AO_MOUSE_RELEASED;
    goal = cursor - line_start(cursor);
    follow();
}

static void open_file(void) {
    char file[256] = "";
    if (may_lose() && ui_ask("Open the file:", file, sizeof file)) load(file);
}

void _start(void) {
    static char labels[] = "New|Open|Save|Save as|Find";
    if (ui_open("Notepad", 560, 400, draw) != 0) ao_exit(1);
    nbuttons = ui_row(buttons, 5, 6, 6, labels);

    char file[256] = "";                    /* a name with spaces comes in pieces */
    for (int i = 1, n = 0; i < ao_argc(); i++) {
        if (i > 1) file[n++] = ' ';
        ao_strcpy(file + n, ao_argv(i));
        n += (int)ao_strlen(ao_argv(i));
    }
    if (file[0]) load(file);

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) {
            if (may_lose()) break;
            continue;
        }
        int key = e.type == UI_KEY ? e.key : 0;
        if (ui_clicked(&e, &buttons[0]) || key == UI_CTRL('n')) { if (may_lose()) empty(); }
        else if (ui_clicked(&e, &buttons[1]) || key == UI_CTRL('o')) open_file();
        else if (ui_clicked(&e, &buttons[2]) || key == UI_CTRL('s')) save(0);
        else if (ui_clicked(&e, &buttons[3])) save(1);
        else if (ui_clicked(&e, &buttons[4]) || key == UI_CTRL('f')) find();
        else if (key == UI_CTRL('g')) find_next();
        else if (key) edit_key(key);
        else if (ui_hit(&e, 0, TOP, ui_w, ui_h - TOP)
              || (ui_moves && e.type == UI_MOUSE && (e.mouse.type == AO_MOUSE_MOVED || e.mouse.type == AO_MOUSE_RELEASED))) edit_mouse(&e.mouse);
        else if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) {
            int last = line_of(size);
            top += 3 * e.mouse.button;
            if (top > last) top = last;
            if (top < 0) top = 0;
        }
    }
    ao_exit(0);
}
