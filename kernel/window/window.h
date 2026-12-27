#ifndef WINDOW_H
#define WINDOW_H

/* Private to kernel/window/: the windows as the kernel has them. Their places, frames and order are the desktop's
 * (apps/desktop/aode/), which asks with SYS_DESKTOP (calls.c). All of it is behind the common lock (smp.h). */

#include <stdint.h>
#include "aode.h"
#include "ao/desktop.h"
#include "canvas.h"
#include "terminal.h"

#define WQUEUE 32

typedef struct {
    int used, id;               /* id counts up: also the order they were opened in */
    char title[WINDOW_TITLE];
    char icon[32];
    uint64_t pid;               /* its program or shell; 0: the first terminal */
    terminal_t* term;           /* the terminal in it, or 0 */
    int w, h;                   /* pixels, or the terminal's columns and rows */
    uint32_t* pixels;           /* w*h; a terminal has none */
    int resizable;
    int x, y;                   /* where the desktop shows its inside */
    volatile int resizing;      /* its surface is being copied: drawing waits */
    int dead;                   /* its program is gone */
    int x0, y0, x1, y1;         /* what changed since the desktop asked */
    uint32_t took;              /* desk_window_t */
    mouse_event_t events[WQUEUE];
    int ev_head, ev_tail;
    int keys[WQUEUE];
    int key_head, key_tail;
} window_t;

/* window.c */
void window_reset(int screen_w, int screen_h);
void window_shut(void);                         /* no window opens any more */
/* One window for each pid: 0 if it has one. */
window_t* window_open(const char* title, int w, int h, uint64_t pid, int resizable);
window_t* window_open_terminal(const char* title, terminal_t* t, uint64_t pid);
void window_remove(window_t* win);
int  window_resize(window_t* win, int w, int h);
void window_changed(window_t* win, int x, int y, int w, int h);
window_t* window_of(uint64_t pid);              /* interrupts off while the result is used */
window_t* window_by_id(int id);
window_t* window_next(int id);                  /* the oldest one after this, or 0 */
window_t* window_front(void);
void window_to_front(int id);                   /* what the desktop says; 0: none is */

/* queue.c */
void window_push_event(window_t* win, const mouse_event_t* e);
void window_push_key(window_t* win, int key);
int  window_pop_event(window_t* win, mouse_event_t* out);
int  window_pop_key(window_t* win);

/* terminal.c */
void termwin_open(void);                        /* the first terminal moves into a window */
window_t* termwin_new(const char* title);
void termwin_gone(window_t* win);               /* its shell ended: before window_remove() */
int  termwin_ask_close(window_t* win, int force);
void termwin_key(window_t* win, int key);
int  termwin_copy(const terminal_t* t);

/* desktop.c */
int  desktop_wanted_to_quit(void);              /* desk_state_t.quit */
void desktop_stays(void);
int  window_sweep(void);                        /* removes the windows of ended programs; how many still have one */

/* config.c: /etc/aode.cfg */
typedef struct {
    int boot;                   /* start the desktop at boot */
    uint32_t color;             /* wallpaper */
    int dark;                   /* windows */
} aode_config_t;

#define C_DESKTOP 0x2458E8      /* the wallpaper, if the settings name no color */
#define C_FACE    (aode_config.dark ? 0x232838 : 0xF0F2F7)     /* a window until its program draws; as UI_FACE */

extern aode_config_t aode_config;
void aode_config_load(void);    /* defaults for what the file does not say */
int  aode_config_save(void);    /* 0, or -1 */

#endif
