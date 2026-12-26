#ifndef AODE_INTERNAL_H
#define AODE_INTERNAL_H

/* Private to kernel/aode/. This is the contract between its files:
 *
 *   core/       starting and ending, the main loop, /etc/aode.cfg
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

#define TASKBAR_HEIGHT 40

enum { MOVED = 1, PRESSED, RELEASED };      /* mouse_event_t.type */

/* The look */
#define C_FACE    (aode_config.dark ? 0x232838 : 0xF0F2F7)     /* a window until its program draws; as UI_FACE */
#define C_TEXT    0x000000
#define C_TITLE   0x2F6FE0      /* what is selected */
#define C_TITLE_TEXT 0xFFFFFF
#define C_DESKTOP 0x2458E8      /* the wallpaper, if the settings name no color */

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
void canvas_blit(canvas_t* c, int x, int y, int w, int h, const uint32_t* pixels);
void canvas_letters(canvas_t* c, int x, int y, const char* s, uint32_t fg);     /* the terminal's 9x18 letters */
void canvas_clock(canvas_t* c, int x, int y, const char* s, uint32_t fg);       /* only digits and ":", 70x88 */
void canvas_date(canvas_t* c, int x, int y, const char* s, uint32_t fg);        /* ASCII, 16x32 */
void canvas_tint(canvas_t* c, int x, int y, int w, int h, uint32_t rgb, uint32_t alpha);        /* 0..255 of rgb over what is there */

static inline uint32_t mix_color(uint32_t under, uint32_t over, uint32_t alpha) {     /* alpha 0..255 */
    uint32_t a = alpha + (alpha >> 7), b = 256 - a;             /* 0..256; red and blue together, then green */
    return (((under & 0xFF00FF) * b + (over & 0xFF00FF) * a) >> 8 & 0xFF00FF) | (((under & 0x00FF00) * b + (over & 0x00FF00) * a) >> 8 & 0x00FF00);
}

/* ── core/ ─────────────────────────────────────────────────────────────── */
void aode_damage(int x, int y, int w, int h);   /* draw this area again soon */
void aode_launch(const char* cmdline);          /* "/bin/paint.aob args"; the bar says why if it does not start */
void aode_quit(void);                           /* back to the shell */

/* core/quit.c, for the main loop */
void quit_reset(void);
int  quit_sweep(void);                          /* removes the windows of ended programs; how many still have one */
int  quit_ready(void);                          /* 1: it was asked to end, and no program is left */
void quit_last(void);                           /* does what aode_quit_then() was given */
void quit_programs(void);                       /* no more windows; ends who opened one at the last moment */

/* ── wm/stack.c ───────────────────────────────────────────────────────────── */
#define MAX_WINDOWS 16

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

/* ── programs/termwin.c ─────────────────────────────────────────────────── */
void termwin_show(void);                        /* brings the first terminal to the front */
void termwin_new(void);                         /* opens another one */

/* ── core/config.c ───────────────────────────────────────────────────────────── */
typedef struct {
    int boot;                   /* start the desktop at boot */
    uint32_t color;             /* wallpaper */
    int dark;                   /* windows */
} aode_config_t;

extern aode_config_t aode_config;
void aode_config_load(void);    /* defaults for what the file does not say */
int  aode_config_save(void);    /* 0, or -1 */

#endif
