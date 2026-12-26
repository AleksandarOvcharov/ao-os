/* What a program's drawing, key and mouse calls mean on the desktop: its own window */
#include "../wm/wm.h"
#include "entropy.h"
#include "process.h"
#include "smp.h"
#include "string.h"
#include "usercopy.h"
#include "utf8.h"

#define PIECE 64                /* rows drawn at a time: interrupts are off meanwhile */
#define FAR 0x10000             /* beyond any screen; keeps the sums below from overflowing */

static uint64_t me(void) { return process_get_current()->pid; }

static int has_window(void) {
    uint64_t flags = arch_irq_save();               /* the desktop may be reordering the list */
    int yes = window_of(me()) != 0;
    arch_irq_restore(flags);
    return yes;
}

int aode_has_window(void) { return aode_active() && has_window(); }

int aode_has_keys(void) {
    uint64_t flags = arch_irq_save();
    window_t* front = window_focused();
    int yes = front && front->pid == me();
    arch_irq_restore(flags);
    return yes;
}

/* The caller's window. One that draws without asking for a window gets this one. */
static int have_window(void) {
    if (has_window()) return 1;
    return window_open(process_get_current()->name, 640, 480, me(), 0) != 0;
}

int aode_window(const char* title, int w, int h) {
    if (has_window()) return -1;
    return window_open(title, w, h, me(), 1) ? 0 : -1;
}

int aode_window_title(const char* title) {
    uint64_t flags = arch_irq_save();
    window_t* win = window_of(me());
    if (win) {
        strncpy(win->title, title, sizeof win->title - 1);
        window_damage(win);                         /* the taskbar looks for itself */
    }
    arch_irq_restore(flags);
    return win ? 0 : -1;
}

int aode_window_size(int* w, int* h) {
    uint64_t flags = arch_irq_save();
    window_t* win = window_of(me());
    if (win) { *w = win->w; *h = win->h; }
    arch_irq_restore(flags);
    return win ? 0 : -1;
}

int aode_screen(int* w, int* h) { return have_window() ? aode_window_size(w, h) : -1; }

/* pixels: a picture in the program's memory; text: a string; neither: a filled rectangle. */
static int draw(int x, int y, int w, int h, const uint32_t* pixels, const char* text, uint32_t fg, uint32_t bg) {
    if (x < -FAR || x > FAR || y < -FAR || y > FAR || w > FAR || h > FAR) return -1;
    if (w <= 0 || h <= 0) return 0;
    if (!have_window()) return -1;
    for (int top = y < 0 ? 0 : y; top < y + h; top += PIECE) {
        uint64_t flags = arch_irq_save();           /* a resize would swap the surface */
        window_t* win;
        while ((win = window_of(me())) && win->resizing) {
            arch_irq_restore(flags);
            process_idle();
            flags = arch_irq_save();
        }
        if (win && top < win->h) {
            canvas_t c = { win->pixels + top * win->w, 0, top, win->w, win->h - top < PIECE ? win->h - top : PIECE };
            if (pixels) {
                user_access_begin();
                canvas_blit(&c, x, y, w, h, pixels);
                user_access_end();
            } else if (text) canvas_text(&c, x, y, text, fg, bg);
            else canvas_fill(&c, x, y, w, h, fg);
            if (top + PIECE >= y + h || top + PIECE >= win->h) window_damage_inside(win, x, y, w, h);
        }
        arch_irq_restore(flags);
        if (!win) return -1;
    }
    return 0;
}

int aode_fill(int x, int y, int w, int h, uint32_t rgb) { return draw(x, y, w, h, 0, 0, rgb, 0); }
int aode_blit(int x, int y, int w, int h, const uint32_t* pixels) { return draw(x, y, w, h, pixels, 0, 0, 0); }
int aode_text(int x, int y, const char* s, int len, uint32_t fg, uint32_t bg) { return draw(x, y, utf8_count(s, len) * 8, 16, 0, s, fg, bg); }

int aode_getkey(void) {
    uint64_t flags = arch_irq_save();
    window_t* win = window_of(me());
    int key = win ? window_pop_key(win) : 0;
    arch_irq_restore(flags);
    return key;
}

/* The program in front of the terminal gets the terminal's events. */
int aode_mouse_event(mouse_event_t* out) {
    uint64_t flags = arch_irq_save();
    window_t* win = window_of(me());
    if (!win && process_is_foreground(me())) win = terminal_current()->window;
    int have = win ? window_pop_event(win, out) : 0;
    arch_irq_restore(flags);
    return have;
}

void aode_mouse(int* x, int* y, int* buttons) {
    uint64_t flags = arch_irq_save();
    window_t* win = window_of(me());
    if (!win) win = terminal_current()->window;
    if (win) {
        *x -= win->x + BORDER;
        *y -= win->y + BORDER + TITLE_H;
        if (win != window_focused()) *buttons = 0;
    }
    arch_irq_restore(flags);
}

void aode_process_gone(uint64_t pid) {
    if (!aode_active()) return;
    common_lock();
    window_t* win;
    while (pid && (win = window_of(pid))) win->dead = 1;        /* two threads may have opened one each */
    common_unlock();
}
