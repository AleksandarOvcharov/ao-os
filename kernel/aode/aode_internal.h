#ifndef AODE_INTERNAL_H
#define AODE_INTERNAL_H

/* Private to kernel/aode/. This is the contract between its files:
 *
 *   core/       starting and ending, the main loop, /aode.cfg
 *   draw/       drawing into memory, and from there to the screen
 *   wm/         the windows, and who gets a key or a mouse event
 *   desktop/    wallpaper, icons and the bar
 *   programs/   what a program's calls mean, and the terminal's window
 *
 * Everything here runs in the AODE process, never in an interrupt, so it may
 * read files. Coordinates are screen pixels, colors 0x00RRGGBB. */

#include <stdint.h>
#include "aode.h"
#include "mouse.h"

#define TASKBAR_HEIGHT 28

/* The look */
#define C_FACE    0xC0C0C0      /* bars, buttons, window borders */
#define C_LIGHT   0xFFFFFF      /* the lit edge of something raised */
#define C_SHADOW  0x808080      /* its other edge */
#define C_TEXT    0x000000
#define C_TITLE   0x000080      /* the focused window, and what is selected */
#define C_TITLE_TEXT 0xFFFFFF
#define C_DESKTOP 0x008080

/* ── draw/canvas.c ─────────────────────────────────────────────────────────────
 * A canvas is a piece of the screen in memory: pixels[0] is at (x, y). Draw
 * with screen coordinates; what falls outside is cut off. The picture is put
 * together in strips, so a draw function runs several times for one update and
 * must draw the same thing each time. */
typedef struct {
    uint32_t* pixels;
    int x, y, w, h;
} canvas_t;

#define NO_COLOR 0xFFFFFFFFu    /* as a background: leave what is there */

void canvas_fill(canvas_t* c, int x, int y, int w, int h, uint32_t rgb);
void canvas_text(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg);   /* 8x16 */
void canvas_label(canvas_t* c, int x, int y, const char* s, int max, uint32_t fg);      /* cut to max characters */
void canvas_blit(canvas_t* c, int x, int y, int w, int h, const uint32_t* pixels);
void canvas_box(canvas_t* c, int x, int y, int w, int h, int pressed);   /* a grey box with 3D edges */

/* ── core/ ─────────────────────────────────────────────────────────────── */
void aode_damage(int x, int y, int w, int h);   /* draw this area again soon */
void aode_launch(const char* cmdline);          /* "/paint.aob args"; the bar says why if it does not start */
void aode_quit(void);                           /* back to the shell */
void aode_quit_then(void (*then)(void));        /* and then this, unless a program stays open */

/* core/quit.c, for the main loop */
void quit_reset(void);
int  quit_sweep(void);                          /* removes the windows of ended programs; how many still have one */
int  quit_ready(void);                          /* 1: it was asked to end, and no program is left */
void quit_last(void);                           /* does what aode_quit_then() was given */
void quit_programs(void);                       /* no more windows; ends who opened one at the last moment */

/* ── wm/stack.c ───────────────────────────────────────────────────────────── */
#define MAX_WINDOWS 8

typedef struct {
    int id;
    char title[32];
    int minimized, focused;
} wm_info_t;

int  wm_list(wm_info_t* out, int max);          /* in the order they were opened; how many */
void wm_activate(int id);                       /* restore, bring to the front, focus */
void wm_minimize(int id);

/* ── desktop/desktop.c ──────────────────────────────────────────────────────────── */
void desktop_init(int width, int height);       /* the screen; the bar covers its last TASKBAR_HEIGHT rows */
void desktop_draw(canvas_t* c);                 /* everything under the windows */
void desktop_mouse(const mouse_event_t* e);     /* only events that hit no window and no bar */

/* ── desktop/icons.c ────────────────────────────────────────────────────────────── */
void icon_draw(canvas_t* c, int x, int y, const char* name);    /* 32x32, of the program called name (no ".aob") */

/* ── desktop/taskbar.c ──────────────────────────────────────────────────────────── */
void taskbar_init(int width, int height);
void taskbar_draw(canvas_t* c);                 /* over the windows: the bar and its open menu */
int  taskbar_mouse(const mouse_event_t* e);     /* gets every event first; 1 if it was for the bar */
void taskbar_tick(void);                        /* many times a second: damage what changed */
void taskbar_say(const char* text);              /* over the window buttons, for three seconds */

/* ── desktop/menu.c ─────────────────────────────────────────────────────── */
void menu_init(int bar_y);
int  menu_is_open(void);
void menu_show(int open);
void menu_draw(canvas_t* c);
int  menu_has(int x, int y);                    /* 1 if it is open and this place is on it */
void menu_point(int x, int y);                  /* the pointer is here */
void menu_press(int x, int y);
void menu_key(uint8_t key);                     /* while it is open: the arrows, Enter and Esc */

/* ── programs/termwin.c ─────────────────────────────────────────────────── */
void termwin_show(void);                        /* brings the terminal to the front */

/* ── core/config.c ───────────────────────────────────────────────────────────── */
typedef struct {
    int boot;                   /* start the desktop at boot */
    uint32_t color;             /* wallpaper */
} aode_config_t;

extern aode_config_t aode_config;
void aode_config_load(void);    /* defaults for what the file does not say */
int  aode_config_save(void);    /* 0, or -1 */

#endif
