/* notepad.aob [file]: a text editor. Ctrl+N: new, Ctrl+O: open, Ctrl+S: save, Ctrl+Q: quit.
 * The mouse or Shift with the arrows, Home and End selects; Ctrl+A: all, Ctrl+C: copy, Ctrl+X: cut, Ctrl+V: paste. */
#include "aoui.h"

#define TEXT_MAX (256 * 1024)       /* the largest file on a live system */
#define TOP 58                      /* the buttons and the file's name */
#define PAD 4

static char text[TEXT_MAX + 1];
static int size, cursor, dirty;
static int mark;                    /* the text from here to the cursor is selected */
static int selecting;               /* the mouse button went down in the text */
static int top, left;               /* the first line and column shown */
static int goal;                    /* the column Up and Down try to keep */
static char name[256];
static int utf8;                    /* the file was UTF-8, and is saved like that */
static char encoded[TEXT_MAX];
static ui_button_t buttons[4];
static int nbuttons;

static int rows(void) { int n = (ui_h - TOP - 2 * PAD) / 16; return n > 0 ? n : 1; }
static int cols(void) { int n = (ui_w - 2 * PAD) / 8; return n > 255 ? 255 : (n > 0 ? n : 1); }

/* ── Places in the text ─────────────────────────────────────────────────── */

static int line_start(int p) { while (p > 0 && text[p - 1] != '\n') p--; return p; }
static int line_end(int p) { while (p < size && text[p] != '\n') p++; return p; }

static int sel_from(void) { return mark < cursor ? mark : cursor; }
static int sel_to(void) { return mark < cursor ? cursor : mark; }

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
    if (col < 0) col = 0;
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

/* ── Drawing ────────────────────────────────────────────────────────────── */

static void draw(void) {
    char title[260];
    int area = ui_h - TOP;
    ao_strcpy(title, dirty ? "* " : "");
    ao_strcpy(title + ao_strlen(title), name[0] ? name : "(no name)");
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, title, (ui_w - 16) / 8, UI_TEXT, UI_FACE);

    int right = PAD + cols() * 8, bottom = PAD + rows() * 16;
    ao_fill_rect(0, TOP, ui_w, PAD, UI_PAPER);
    ao_fill_rect(0, TOP, PAD, area, UI_PAPER);
    ao_fill_rect(right, TOP, ui_w - right, area, UI_PAPER);
    ao_fill_rect(0, TOP + bottom, ui_w, area - bottom, UI_PAPER);

    int p = start_of(top), more = line_of(p) == top;    /* nothing if the text ends above */
    for (int y = 0; y < rows(); y++) {
        char line[256];
        int e = more ? line_end(p) : p, py = TOP + PAD + y * 16;
        for (int k = 0, i = p + left; k < cols(); k++, i++) line[k] = !more || i >= e || (unsigned char)text[i] < ' ' ? ' ' : text[i];
        line[cols()] = '\0';
        int from = sel_from() - p - left, to = sel_to() - p - left;     /* the end of a line counts as a character */
        if (to > e + 1 - p - left) to = e + 1 - p - left;
        if (to > cols()) to = cols();
        if (from < 0) from = 0;
        if (!more || from >= to) from = to = 0;
        ui_text(PAD, py, line, from, UI_TEXT, UI_PAPER);
        ui_text(PAD + from * 8, py, line + from, to - from, UI_SELECT_TEXT, UI_SELECT);
        ui_text(PAD + to * 8, py, line + to, cols() - to, UI_TEXT, UI_PAPER);
        int col = cursor - p - left;
        if (more && cursor >= p && cursor <= e && col >= 0 && col < cols()) ao_fill_rect(PAD + col * 8, py, 2, 16, UI_TEXT);
        more = more && e < size;
        p = e + 1;
    }
}

/* ── Files ──────────────────────────────────────────────────────────────── */

/* The file's name in the window's title and so on the taskbar. */
static void show_name(void) {
    char title[32] = "Notepad";
    const char* file = name;
    for (const char* p = name; *p; p++) if (*p == '/') file = p + 1;
    int n = 0;
    while (file[n] && n < 31) { title[n] = file[n]; n++; }
    for (const char* p = " - Notepad"; file[0] && *p && n < 31; p++) title[n++] = *p;
    if (n) title[n] = '\0';
    ao_window_title(title);
}

static void empty(void) {
    size = cursor = mark = top = left = goal = dirty = utf8 = 0;
    text[0] = name[0] = '\0';
    show_name();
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
    size = utf8_to_cp1251(text, n, 0);
    if (size < 0) size = n;
    utf8 = size != n;
    ao_strcpy(name, file);
    show_name();
}

/* 1 if the text is in the file now. */
static int save(int ask_name) {
    char file[256];
    ao_strcpy(file, name);
    if (ask_name || !name[0]) {
        if (!ui_ask("Save as:", file, sizeof file)) return 0;
        int fd = ao_strcmp(file, name) != 0 ? ao_open(file) : -1;
        if (fd >= 0) {
            ao_close(fd);
            if (ui_message("This file exists. Replace it?", "Yes|No") != 0) return 0;
        }
    }
    int length = utf8 ? cp1251_to_utf8(text, size, 0) : size;
    if (length > TEXT_MAX) { ui_message("The file would be too big (over 256 KB).", "OK"); return 0; }
    if (utf8) cp1251_to_utf8(text, size, encoded);
    if (ao_write_file(file, utf8 ? encoded : text, (uint32_t)length) != 0) { ui_message("The file could not be saved.\nThe text is still here.", "OK"); return 0; }
    ao_strcpy(name, file);
    show_name();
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
static int copy(void) {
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

static void edit_key(int key) {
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

static void open_file(void) {
    char file[256] = "";
    if (may_lose() && ui_ask("Open the file:", file, sizeof file)) load(file);
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    static char labels[] = "New|Open|Save|Save as";
    if (ui_open("Notepad", 560, 400, draw) != 0) ao_exit(1);
    ui_drags = 1;
    nbuttons = ui_row(buttons, 4, 6, 6, labels);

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
        int pressed = e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_PRESSED;
        int in_text = ui_hit(&e, 0, TOP, ui_w, ui_h - TOP);
        if (pressed) selecting = in_text;
        if (ui_clicked(&e, &buttons[0]) || key == UI_CTRL('n')) { if (may_lose()) empty(); }
        else if (ui_clicked(&e, &buttons[1]) || key == UI_CTRL('o')) open_file();
        else if (ui_clicked(&e, &buttons[2]) || key == UI_CTRL('s')) save(0);
        else if (ui_clicked(&e, &buttons[3])) save(1);
        else if (key == UI_CTRL('c')) copy();
        else if (key == UI_CTRL('a')) { mark = 0; cursor = size; goal = cursor - line_start(cursor); }
        else if (key) edit_key(key);
        else if (in_text || (selecting && e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_MOVED)) {
            int line = e.mouse.y < TOP ? top - 1 : top + (e.mouse.y - TOP - PAD) / 16;
            put_cursor(line < 0 ? 0 : line, left + (e.mouse.x - PAD + 4) / 8);
            if (in_text) mark = cursor;
            follow();                       /* a drag past the edge scrolls */
            goal = cursor - line_start(cursor);
        } else if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) {
            int last = line_of(size);
            top += 3 * e.mouse.button;
            if (top > last) top = last;
            if (top < 0) top = 0;
        }
    }
    ao_exit(0);
}
