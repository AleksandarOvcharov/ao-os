#ifndef WM_H
#define WM_H

/* What wm/ shares with core/ and draw/. The rest of AODE uses only aode_internal.h. */

#include "../aode_internal.h"

#define BORDER    4
#define TITLE_H   20
#define BUTTON_W  18
#define GRIP      14            /* the corner that resizes */

#define C_TERM       0x161822   /* the terminal */
#define C_FRAME      0x2C3142   /* around the window in front, and around the others */
#define C_FRAME_BACK 0x20232F

typedef struct {
    int used, id;               /* id counts up: also the order they were opened in */
    char title[WINDOW_TITLE];
    char icon[32];              /* its program's name: the title may become a page's or a file's */
    int program;                /* its program's or shell's pid; 0: the first terminal */
    int terminal;               /* DESK_IS_TERMINAL and so on (ao/desktop.h), or 0 */
    int cols, rows;             /* of a terminal */
    int x, y;                   /* the frame's corner on the screen */
    int w, h;                   /* the inside */
    int minimized, resizable;
    int maximized, old_x, old_y, old_w, old_h;      /* and where it goes back to */
    int closing;                /* was asked to end, and did not react yet */
    uint32_t took;
    int told, told_x, told_y;   /* what the kernel knows of its place */
} window_t;

enum { HIT_NONE, HIT_INSIDE, HIT_TITLE, HIT_MINIMIZE, HIT_MAXIMIZE, HIT_CLOSE, HIT_RESIZE };

/* window.c */
void window_reset(int screen_w, int screen_h);
void window_sync(void);                         /* asks the kernel which windows there are, and what changed in them */
void window_tell(void);                         /* and tells it where they are */
void window_ask_close(window_t* win);
int  window_resize(window_t* win, int w, int h);
void window_move(window_t* win, int x, int y);   /* its title stays where the pointer can take it */
enum { PLACE_ALL, PLACE_LEFT, PLACE_RIGHT };
void window_place(window_t* win, int where);    /* the whole desktop or half of it; window_maximize() goes back */
void window_maximize(window_t* win);            /* over the whole desktop, or back */
void window_damage(const window_t* win);
void window_damage_inside(const window_t* win, int x, int y, int w, int h);

/* stack.c. The first two are for window.c. */
void stack_add(window_t* win);                  /* in front */
void stack_remove(window_t* win);
void stack_reset(void);
window_t* window_of(int program);
window_t* window_by_id(int id);
window_t* window_focused(void);                 /* the one in front, or 0 */
window_t* window_at(int x, int y);
window_t* window_next(void);                    /* the one furthest back, for Alt+Tab */
int  window_stack(window_t** out);              /* back to front */
void window_show_desktop(void);                 /* minimizes all, or brings those back */

/* inside.c */
void inside_draw(canvas_t* c, const window_t* win);
int  terminal_w(int cols);
int  terminal_h(int rows);
void terminal_cell(const window_t* win, int x, int y, int* col, int* row);      /* the character at a place in the window */
void terminal_damage(const window_t* win, int x0, int y0, int x1, int y1);      /* in characters */

/* terminals.c */
int  terminal_mouse(window_t* win, const mouse_event_t* e);     /* 1 if it selected; else it is for the program there */
void terminal_key(window_t* win, int key);
void terminal_paste(void);      /* called again and again */
int  terminal_run(const char* cmdline);         /* 0, or -1: no room */

/* frame.c */
void frame_draw(canvas_t* c, const window_t* win, int focused);
int  frame_hit(const window_t* win, int x, int y);

/* ../draw/compose.c */
void compose_reset(int screen_w, int screen_h);
void compose_strip(canvas_t* c);                /* the picture as it is now, in this part of the screen */
void compose_run(void);         /* draws what was damaged since the last time */

/* input.c */
void input_reset(int screen_w, int screen_h);
void input_run(void);

/* ../draw/shot.c */
void screenshot(int screen_w, int screen_h);

/* ../desktop/popup.c: the menu of the right button on the wallpaper */
void popup_open(int x, int y, int screen_w, int screen_h);
void popup_close(void);
void popup_draw(canvas_t* c);
int  popup_mouse(const mouse_event_t* e);       /* 1 if it was for the menu */
int  popup_key(int key);

/* ../desktop/rest.c: only the time on the wallpaper */
void rest_start(int screen_w, int screen_h);
void rest_end(void);
int  rest_is_on(void);
void rest_tick(void);
void rest_draw(canvas_t* c);

#endif
