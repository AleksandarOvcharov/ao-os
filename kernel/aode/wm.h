#ifndef WM_H
#define WM_H

/* What window.c, frame.c, compose.c, input.c, termwin.c and
 * program.c share. The rest of AODE uses only aode_internal.h. */

#include "aode_internal.h"

#define BORDER    4
#define TITLE_H   20
#define BUTTON_W  18
#define GRIP      14            /* the corner that resizes */
#define WQUEUE    32

#define C_TERM       0x161822   /* the terminal */
#define C_FRAME      0x2C3142   /* around the window in front, and around the others */
#define C_FRAME_BACK 0x20232F

typedef struct {
    int used, id;               /* id counts up: also the order they were opened in */
    char title[32];
    uint64_t pid;               /* 0: the terminal */
    int x, y;                   /* the frame's corner on the screen */
    int w, h;                   /* the inside */
    uint32_t* pixels;           /* w*h */
    int minimized, resizable;
    int maximized, old_x, old_y, old_w, old_h;      /* and where it goes back to */
    volatile int resizing;      /* its surface is being copied: drawing waits */
    int dead;                   /* its program is gone: the main loop removes it */
    int closing;                /* was asked to end, and did not react yet */
    mouse_event_t events[WQUEUE];
    int ev_head, ev_tail;
    uint8_t keys[WQUEUE];
    int key_head, key_tail;
} window_t;

enum { HIT_NONE, HIT_INSIDE, HIT_TITLE, HIT_MINIMIZE, HIT_MAXIMIZE, HIT_CLOSE, HIT_RESIZE };

/* window.c. Windows may be opened by any process; they are resized, moved and
 * removed only by the AODE process, so it can use one without a lock. */
void window_reset(int screen_w, int screen_h);
void window_shut(void);                         /* no window opens any more */
/* One window for each pid: 0 if it has one. */
window_t* window_open(const char* title, int w, int h, uint64_t pid, int resizable);
void window_remove(window_t* win);
int  window_resize(window_t* win, int w, int h);
enum { PLACE_ALL, PLACE_LEFT, PLACE_RIGHT };
void window_place(window_t* win, int where);   /* the whole desktop or half of it; window_maximize() goes back */
void window_maximize(window_t* win);            /* over the whole desktop, or back */
window_t* window_of(uint64_t pid);              /* interrupts off while the result is used, unless in AODE */
window_t* window_focused(void);                 /* the one in front, or 0 */
window_t* window_at(int x, int y);
window_t* window_next(void);                    /* the one furthest back, for Alt+Tab */
int  window_stack(window_t** out);              /* back to front */
void window_show_desktop(void);                 /* minimizes all, or brings those back */
void window_damage(const window_t* win);
void window_damage_inside(const window_t* win, int x, int y, int w, int h);
void window_push_event(window_t* win, const mouse_event_t* e);
void window_push_key(window_t* win, uint8_t key);
int  window_pop_event(window_t* win, mouse_event_t* out);
uint8_t window_pop_key(window_t* win);
void window_ask_close(window_t* win);

/* frame.c */
void frame_draw(canvas_t* c, const window_t* win, int focused);
int  frame_hit(const window_t* win, int x, int y);

/* compose.c */
void compose_reset(int screen_w, int screen_h);
void compose_strip(canvas_t* c);                 /* the picture as it is now, in this part of the screen */
void compose_run(void);         /* draws what was damaged since the last time */

/* shot.c */
void screenshot(int screen_w, int screen_h);     /* into a file; the bar says which */

/* popup.c: the menu of the right button on the wallpaper */
void popup_open(int x, int y, int screen_w, int screen_h);
void popup_close(void);
void popup_draw(canvas_t* c);
int  popup_mouse(const mouse_event_t* e);       /* gets every event first; 1 if it was for the menu */
int  popup_key(uint8_t key);                    /* the same */

/* rest.c: only the time on the wallpaper, until a key or a button is pressed */
void rest_start(int screen_w, int screen_h);
void rest_end(void);
int  rest_is_on(void);
void rest_draw(canvas_t* c);
void rest_tick(void);

/* input.c */
void input_reset(int screen_w, int screen_h);
void input_run(void);

/* termwin.c */
int  termwin_open(void);        /* 0, or -1 */
void termwin_close(void);
window_t* termwin(void);
void termwin_cell(int x, int y, int* col, int* row);    /* which letter is at this place of the inside */
int  termwin_run(const char* cmdline);

#endif
