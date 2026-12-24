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

/* The colors follow the settings, also while the program runs: use them when drawing, not in a constant. */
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

/* Weak: a program of several files has them once. */
#define UI_STATE __attribute__((weak))
UI_STATE int ui_w, ui_h;        /* the window's inside */
UI_STATE int ui_windowed;       /* 0: the whole screen, without the desktop */
UI_STATE void (*ui_draw)(void); /* the program's own drawing, for what a box covered */
UI_STATE volatile int ui_closing, ui_copying;
UI_STATE int ui_dark;           /* 1: the settings ask for dark windows */
UI_STATE int ui_drags;          /* set it to 1 to get the moves with the left button down as well */
UI_STATE int ui_moves;          /* and this one for all moves and the releases */
UI_STATE int ui_every, ui_last; /* more than 0: a UI_TICK after so many hundredths of a second */

static void ui_on_term(int sig) { (void)sig; ui_closing = 1; }
static void ui_on_int(int sig) { (void)sig; ui_copying = 1; }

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
    ao_signal(SIGINT, ui_on_int);           /* without the desktop: there Ctrl+C is a key like the others */
    return 0;
}

/* Waits for a key, a mouse button, the wheel, a new size or other colors. Closing the window and Ctrl+Q give UI_CLOSE.
 * Moves of the mouse are left out (but see ui_drags and ui_moves), so a program may draw everything again after each event. */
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
        if (ui_copying) { ui_copying = 0; e->key = UI_CTRL('c'); }
        if (e->key) { e->type = e->key == UI_CTRL('q') ? UI_CLOSE : UI_KEY; return; }
        if (ao_mouse_event(&e->mouse) == 1) {
            if (!ui_moves && e->mouse.type == AO_MOUSE_RELEASED) continue;
            if (!ui_moves && e->mouse.type == AO_MOUSE_MOVED && !(ui_drags && (e->mouse.buttons & AO_MOUSE_LEFT))) continue;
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

#include "aoui/draw.h"
#include "aoui/button.h"
#include "aoui/list.h"
#include "aoui/dialog.h"

#endif
