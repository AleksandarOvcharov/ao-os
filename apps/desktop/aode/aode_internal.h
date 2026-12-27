#ifndef AODE_INTERNAL_H
#define AODE_INTERNAL_H

/* The contract between the files of the desktop:
 *
 *   main.c      the start and the main loop
 *   sys.c       what it asks of the system
 *   core/       starting programs, and the end
 *   draw/       the picture, and from there to the screen
 *   wm/         the windows, and who gets a key or a mouse event
 *   desktop/    wallpaper, icons and the bar
 *
 * Coordinates are screen pixels, colors 0x00RRGGBB. */

#include <stdint.h>
#include "sys.h"
#include "canvas.h"             /* kernel/window/: the same drawing as in programs' windows */

#define TASKBAR_HEIGHT 40
#define TIMER_HZ 100            /* sys_ticks() in a second */
#define BIN "/bin/"

enum { MOVED = 1, PRESSED, RELEASED };      /* mouse_event_t.type */

/* The look */
#define C_TEXT    0x000000
#define C_TITLE   0x2F6FE0      /* what is selected */
#define C_TITLE_TEXT 0xFFFFFF

/* ── draw/letters.c ───────────────────────────────────────────────────── */
void canvas_letters(canvas_t* c, int x, int y, const char* s, uint32_t fg);     /* the terminal's 9x18 letters */
void canvas_clock(canvas_t* c, int x, int y, const char* s, uint32_t fg);       /* only digits and ":", 70x88 */
void canvas_date(canvas_t* c, int x, int y, const char* s, uint32_t fg);        /* ASCII, 16x32 */

/* ── core/ ─────────────────────────────────────────────────────────────── */
void aode_damage(int x, int y, int w, int h);   /* draw this area again soon */
void aode_launch(const char* cmdline);          /* "/bin/paint.aob args"; the bar says why if it does not start */
void aode_quit(void);                           /* back to the shell */
void bootmenu(void);                            /* the program is the boot menu instead; does not come back */

void aode_quit_then(int how);                   /* DESK_RESTART or DESK_TURN_OFF */
int  quit_ready(void);                          /* 1: it was asked to end, and no program is left */
int  quit_how(void);                            /* what to end with */

/* ── wm/stack.c ───────────────────────────────────────────────────────────── */
#define MAX_WINDOWS DESK_WINDOWS_MAX

typedef struct {
    int id;
    char title[WINDOW_TITLE], icon[32];
    int minimized, focused;
} wm_info_t;

int  wm_list(wm_info_t* out, int max);          /* in the order they were opened; how many */
void wm_activate(int id);                       /* restore, bring to the front, focus */
void wm_minimize(int id);

/* ── desktop/desktop.c ──────────────────────────────────────────────────────────── */
void desktop_init(int width, int height);       /* the screen; the bar covers its last TASKBAR_HEIGHT rows */
void desktop_draw(canvas_t* c);                 /* everything under the windows */
void desktop_mouse(const mouse_event_t* e);     /* only events that hit no window and no bar */

/* ── desktop/wallpaper.c ────────────────────────────────────────────────── */
void wallpaper_init(int width, int height);
void wallpaper_draw(canvas_t* c);

/* ── desktop/icons.c ────────────────────────────────────────────────────── */
/* Of the program called name (no ".aob"), 48 or 24 pixels wide, or a sign of 20. 0 if there is none. */
int icon_known(const char* name);               /* there is an icon with this name */
int icon_draw(canvas_t* c, int x, int y, const char* name, int size);

/* ── desktop/taskbar.c ──────────────────────────────────────────────────────────── */
void taskbar_init(int width, int height);
void taskbar_draw(canvas_t* c);                 /* over the windows: the bar and its open menu */
int  taskbar_mouse(const mouse_event_t* e);     /* gets every event first; 1 if it was for the bar */
void taskbar_tick(void);                        /* many times a second: damage what changed */

/* ── desktop/tray.c ─────────────────────────────────────────────────────── */
void taskbar_say(const char* text);             /* at the right, above the bar, until the next click */
void tray_tell(const char* first, const char* second);      /* the same with two lines */
void tray_press(int x);                         /* tells about the sign there, or hides what is told (x < 0) */

/* ── desktop/menu.c ─────────────────────────────────────────────────────── */
int  menu_is_open(void);
void menu_show(int on);
int  menu_key(int key);                     /* gets every key; 1 if it was for the open menu */

/* ── wm/terminals.c ─────────────────────────────────────────────────────── */
void terminal_show(void);                       /* brings the first terminal to the front */
void terminal_new(void);                        /* opens another one */

#endif
