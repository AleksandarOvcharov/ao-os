#ifndef AOUI_H
#define AOUI_H

/* A small toolkit for programs with a window: buttons, a list, message boxes and
 * questions with a text field. Header only; it includes ao.h.
 *
 *   static void draw(void) { ... }          draws everything, for a ui_w * ui_h window
 *
 *   void _start(void) {
 *       if (ui_open("Title", 400, 300, draw) != 0) ao_exit(1);
 *       for (;;) {
 *           draw();
 *           ui_event_t e;
 *           ui_wait(&e);
 *           if (e.type == UI_CLOSE) break;
 *           ...
 *       }
 *       ao_exit(0);
 *   }
 *
 * Without the desktop the program has the whole screen instead of a window. */

#include "ao.h"
#include "letters.h"

/* The colors follow the settings, also while the program runs: use them when drawing, not in a constant. */
static int ui_dark;
#define UI_COLOR(light, dark) (ui_dark ? (dark) : (light))
#define UI_FACE   UI_COLOR(0xF0F2F7, 0x232838)
#define UI_SHADOW UI_COLOR(0xB4BBCB, 0x4A5268)      /* edges */
#define UI_TEXT   UI_COLOR(0x1B1F2A, 0xE6E9F0)
#define UI_PAPER  UI_COLOR(0xFFFFFF, 0x171A24)      /* behind text that can be edited or chosen */
#define UI_BAD    UI_COLOR(0xC02020, 0xFF7B72)
#define UI_GOOD   UI_COLOR(0x1E8A3C, 0x7EE787)
#define UI_SELECT 0x2F6FE0
#define UI_SELECT_TEXT 0xFFFFFF

#define UI_CTRL(c) ((c) - 'a' + 1)

enum { UI_KEY = 1, UI_MOUSE, UI_RESIZE, UI_CLOSE, UI_TICK };

typedef struct {
    int type;
    int key;                    /* UI_KEY */
    ao_mouse_event_t mouse;     /* UI_MOUSE */
} ui_event_t;

static int ui_w, ui_h;          /* the window's inside */
static int ui_windowed;         /* 0: the whole screen, without the desktop */
static void (*ui_draw)(void);   /* the program's own drawing, for what a box covered */
static volatile int ui_closing;
static int ui_every, ui_last;   /* more than 0: a UI_TICK after so many hundredths of a second */
static int ui_moves;            /* 1: the program wants to see moves and releases of the mouse too */

static void ui_on_term(int sig) { (void)sig; ui_closing = 1; }

/* 0, or -1 (with a message in the terminal) if there is nothing to draw on. */
static inline int ui_open(const char* title, int w, int h, void (*draw)(void)) {
    ao_screen_t s;
    ui_windowed = ao_window(title, w, h) == 0;
    if (ao_screen(&s) != 0) {
        ao_println("No window: this needs a graphics mode and free memory");
        return -1;
    }
    ui_w = s.width;
    ui_h = s.height;
    ui_draw = draw;
    ui_dark = ao_dark() == 1;
    ao_signal(SIGTERM, ui_on_term);
    return 0;
}

/* Waits for a key, a mouse button, the wheel, a new size or other colors. Closing the window and Ctrl+Q give UI_CLOSE.
 * Moves of the mouse are left out, so a program may draw everything again after each event. */
static inline void ui_wait(ui_event_t* e) {
    for (;;) {
        int w, h;
        if (ui_closing) { ui_closing = 0; e->type = UI_CLOSE; return; }
        if (ao_window_size(&w, &h) == 0 && (w != ui_w || h != ui_h)) {
            ui_w = w;
            ui_h = h;
            e->type = UI_RESIZE;
            return;
        }
        if ((ao_dark() == 1) != ui_dark) {      /* everything is to be drawn again, as in a new size */
            ui_dark = !ui_dark;
            e->type = UI_RESIZE;
            return;
        }
        e->key = ao_getkey();
        if (e->key) { e->type = e->key == UI_CTRL('q') ? UI_CLOSE : UI_KEY; return; }
        if (ao_mouse_event(&e->mouse) == 1) {
            if (!ui_moves && (e->mouse.type == AO_MOUSE_MOVED || e->mouse.type == AO_MOUSE_RELEASED)) continue;
            e->type = UI_MOUSE;
            return;
        }
        if (ui_every && ao_uptime() - ui_last >= ui_every) {
            ui_last = ao_uptime();
            e->type = UI_TICK;
            return;
        }
        ao_sleep_ticks(1);
    }
}

/* ── Drawing ────────────────────────────────────────────────────────────── */

/* A flat box with an edge: something to press, or (field) to write or choose in. */
static inline void ui_box(int x, int y, int w, int h, int field) {
    ao_fill_rect(x, y, w, h, UI_SHADOW);
    ao_fill_rect(x + 1, y + 1, w - 2, h - 2, field ? UI_PAPER : UI_FACE);
}

/* Exactly width characters: cut, or filled up with spaces. */
static inline void ui_text(int x, int y, const char* s, int width, uint32_t fg, uint32_t bg) {
    char line[256];
    if (width > 255) width = 255;
    if (width <= 0) return;
    for (int i = 0; i < width; i++) line[i] = *s ? *s++ : ' ';
    line[width] = '\0';
    ao_draw_text(x, y, line, fg, bg);
}

/* ── Buttons ────────────────────────────────────────────────────────────── */

#define UI_BUTTON_H 24

typedef struct { int x, y, w; const char* label; } ui_button_t;

static inline int ui_label_w(const char* label) { return (int)ao_strlen(label) * 8 + 24; }

static inline void ui_draw_button(const ui_button_t* b) {
    ui_box(b->x, b->y, b->w, UI_BUTTON_H, 0);
    ao_draw_text(b->x + (b->w - (int)ao_strlen(b->label) * 8) / 2, b->y + 4, b->label, UI_TEXT, UI_FACE);
}

/* The left button went down inside this area. */
static inline int ui_hit(const ui_event_t* e, int x, int y, int w, int h) {
    return e->type == UI_MOUSE && e->mouse.type == AO_MOUSE_PRESSED && e->mouse.button == AO_MOUSE_LEFT
        && e->mouse.x >= x && e->mouse.x < x + w && e->mouse.y >= y && e->mouse.y < y + h;
}

static inline int ui_clicked(const ui_event_t* e, const ui_button_t* b) {
    return ui_hit(e, b->x, b->y, b->w, UI_BUTTON_H);
}

/* Buttons side by side from x on. labels: "One|Two|Three". Returns how many. */
static inline int ui_row(ui_button_t* out, int max, int x, int y, char* labels) {
    int n = 0;
    while (*labels && n < max) {
        char* end = labels;
        while (*end && *end != '|') end++;
        int more = *end == '|';
        *end = '\0';
        out[n] = (ui_button_t){ x, y, ui_label_w(labels), labels };
        x += out[n++].w + 6;
        labels = end + more;
    }
    return n;
}

/* ── A list with a scroll bar ───────────────────────────────────────────── */

#define UI_ROW 18
#define UI_BAR 16

typedef struct {
    int x, y, w, h;
    int count, at, top;                     /* at: the chosen one */
    void (*text)(int i, char* out);         /* row i, at most 255 characters */
    int clicked_at, clicked;                /* for the double click */
} ui_list_t;

static inline int ui_list_rows(const ui_list_t* l) { int n = (l->h - 4) / UI_ROW; return n > 0 ? n : 1; }

/* Keeps at and top where there is something. */
static inline void ui_list_clamp(ui_list_t* l) {
    int last = l->count - ui_list_rows(l);
    if (l->at >= l->count) l->at = l->count - 1;
    if (l->at < 0) l->at = 0;
    if (l->top > last) l->top = last;
    if (l->top < 0) l->top = 0;
}

/* Scrolls until the chosen one can be seen. */
static inline void ui_list_show(ui_list_t* l) {
    ui_list_clamp(l);
    if (l->at < l->top) l->top = l->at;
    if (l->at >= l->top + ui_list_rows(l)) l->top = l->at - ui_list_rows(l) + 1;
}

static inline void ui_draw_list(ui_list_t* l) {
    int rows = ui_list_rows(l), inner = l->w - UI_BAR - 4;
    ui_list_clamp(l);
    ui_box(l->x, l->y, l->w, l->h, 1);
    ao_fill_rect(l->x + 2, l->y + 2, inner, l->h - 4, UI_PAPER);
    for (int i = l->top; i < l->count && i < l->top + rows; i++) {
        char line[256];
        int y = l->y + 2 + (i - l->top) * UI_ROW, on = i == l->at;
        l->text(i, line);
        if (on) ao_fill_rect(l->x + 2, y, inner, UI_ROW, UI_SELECT);
        ui_text(l->x + 6, y + 1, line, (inner - 8) / 8, on ? UI_SELECT_TEXT : UI_TEXT, on ? UI_SELECT : UI_PAPER);
    }
    if (l->count > rows) {                  /* the thumb: which part is seen */
        int room = l->h - 4, size = room * rows / l->count;
        if (size < 12) size = 12;
        ui_box(l->x + l->w - UI_BAR - 2, l->y + 2 + (room - size) * l->top / (l->count - rows), UI_BAR, size, 0);
    }
}

/* Gives the list an event. 1: the chosen one was opened (Enter, double click). */
static inline int ui_list_event(ui_list_t* l, const ui_event_t* e) {
    int rows = ui_list_rows(l);
    if (e->type == UI_KEY) {
        if (e->key == '\n') return l->count > 0;
        if (e->key == AO_KEY_UP) l->at--;
        else if (e->key == AO_KEY_DOWN) l->at++;
        else if (e->key == AO_KEY_PAGEUP) l->at -= rows;
        else if (e->key == AO_KEY_PAGEDOWN) l->at += rows;
        else return 0;
        ui_list_show(l);
        return 0;
    }
    if (e->type == UI_MOUSE && e->mouse.type == AO_MOUSE_WHEEL) l->top += 3 * e->mouse.button;
    if (ui_hit(e, l->x + l->w - UI_BAR - 2, l->y, UI_BAR + 2, l->h))      /* above or below the middle */
        l->top += e->mouse.y < l->y + l->h / 2 ? -rows : rows;
    else if (ui_hit(e, l->x, l->y + 2, l->w, rows * UI_ROW)) {
        int i = l->top + (e->mouse.y - l->y - 2) / UI_ROW, now = ao_uptime();
        if (i < l->count) {
            int twice = l->clicked && i == l->at && now - l->clicked_at <= 50;
            l->at = i;
            l->clicked = !twice;
            l->clicked_at = now;
            return twice;
        }
    }
    ui_list_clamp(l);
    return 0;
}

/* What a key does in a text field of at most max - 1 characters: typing, Backspace, Ctrl+U empties it,
 * Ctrl+C copies all of it, Ctrl+V pastes one line at its end. */
static inline void ui_field_key(char* field, int max, int key) {
    int size = (int)ao_strlen(field);
    if (key == '\b' && size) field[--size] = '\0';
    if (key == UI_CTRL('u')) field[0] = '\0';
    if (key == UI_CTRL('c')) ao_clip_set(field, (uint32_t)size);
    if (key == UI_CTRL('v')) {
        int n = ao_clip_get(field + size, (uint32_t)(max - 1 - size)), i = 0;
        while (i < n && (unsigned char)field[size + i] >= ' ') i++;
        field[size + i] = '\0';
    }
    if (letter_key(key) && size < max - 1) { field[size] = (char)key; field[size + 1] = '\0'; }
}

/* ── Boxes that wait for an answer ──────────────────────────────────────── */

/* text (lines separated by '\n'), the buttons of labels ("Yes|No") and, if field is not 0,
 * a text field of at most max - 1 characters. Returns the button's number, or -1 for Esc and
 * closing the window. Enter is the first button; a letter is the button that starts with it. */
static inline int ui_dialog(const char* text, const char* labels, char* field, int max) {
    char names[64];
    ui_button_t b[4];
    int lines = 1, widest = 24, len = 0, row_w = -6, n, answer = -2;
    for (const char* p = text; *p; p++) {
        if (*p == '\n') { lines++; len = 0; } else if (++len > widest) widest = len;
    }
    for (n = 0; labels[n] && n < 63; n++) names[n] = labels[n];
    names[n] = '\0';
    n = ui_row(b, 4, 0, 0, names);
    for (int i = 0; i < n; i++) row_w += b[i].w + 6;
    if (field && widest < 40) widest = 40;
    int w = widest * 8 + 32, h = lines * 16 + (field ? 32 : 0) + UI_BUTTON_H + 40;
    if (w < row_w + 32) w = row_w + 32;

    while (answer == -2) {
        int x = (ui_w - w) / 2, y = (ui_h - h) / 2;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        ui_box(x, y, w, h, 0);
        ao_fill_rect(x + 3, y + 3, w - 6, 3, UI_SELECT);
        const char* p = text;
        for (int i = 0; i < lines; i++) {
            char line[128];
            int k = 0;
            for (; *p && *p != '\n'; p++) if (k < 127) line[k++] = *p;
            if (*p) p++;
            line[k] = '\0';
            ao_draw_text(x + 16, y + 14 + i * 16, line, UI_TEXT, UI_FACE);
        }
        int bx = x + (w - row_w) / 2;
        for (int i = 0; i < n; i++) {
            b[i].x = bx;
            b[i].y = y + h - UI_BUTTON_H - 12;
            bx += b[i].w + 6;
            ui_draw_button(&b[i]);
        }
        int fy = y + 14 + lines * 16 + 6, room = (w - 40) / 8;
        for (;;) {                              /* only the field changes until something is redrawn */
            if (field) {
                char shown[256];
                int size = (int)ao_strlen(field), from = size > room - 1 ? size - room + 1 : 0;
                ao_strcpy(shown, field + from);
                ao_strcpy(shown + size - from, "_");
                ui_box(x + 16, fy, w - 32, 22, 1);
                ui_text(x + 20, fy + 3, shown, room, UI_TEXT, UI_PAPER);
            }
            ui_event_t e;
            ui_wait(&e);
            if (e.type == UI_CLOSE) { answer = -1; break; }
            if (e.type == UI_RESIZE) { ui_draw(); break; }
            for (int i = 0; i < n; i++) if (ui_clicked(&e, &b[i])) answer = i;
            if (e.type == UI_KEY) {
                if (e.key == '\n') answer = 0;
                if (e.key == 27) answer = -1;
                if (field) ui_field_key(field, max, e.key);
                else {
                    for (int i = 0; i < n; i++) if ((e.key | 0x20) == (b[i].label[0] | 0x20)) answer = i;
                }
            }
            if (answer != -2) break;
        }
    }
    ui_draw();
    return answer;
}

static inline int ui_message(const char* text, const char* labels) { return ui_dialog(text, labels, 0, 0); }

/* A line of text. 1 if it was given: OK, and not empty. */
static inline int ui_ask(const char* question, char* field, int max) {
    return ui_dialog(question, "OK|Cancel", field, max) == 0 && field[0];
}

#endif
