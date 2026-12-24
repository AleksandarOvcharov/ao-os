#ifndef AODE_INTERNAL_H
#define AODE_INTERNAL_H

/* Private to kernel/aode/. This is the contract between its files:
 *
 *   canvas.c    drawing into memory
 *   window.c    the window list and what is done to windows
 *   wallpaper.c what is behind everything
 *   desktop.c   the icons on it
 *   taskbar.c   the bar, its menu and clock
 *   layout.c    the keyboard's language
 *   config.c    /aode.cfg
 *   aode.c      the main loop, which calls the others
 *
 * Everything here runs in the AODE process, never in an interrupt, so it may
 * read files. Coordinates are screen pixels, colors 0x00RRGGBB. */

#include <stdint.h>
#include "aode.h"
#include "mouse.h"

#define TASKBAR_HEIGHT 40

/* The look */
#define C_FACE    (aode_config.dark ? 0x232838 : 0xF0F2F7)     /* a window until its program draws; as UI_FACE */
#define C_TEXT    0x000000
#define C_TITLE   0x2F6FE0      /* what is selected */
#define C_TITLE_TEXT 0xFFFFFF
#define C_DESKTOP 0x2458E8      /* the wallpaper, if the settings name no color */

/* ── canvas.c ─────────────────────────────────────────────────────────────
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

/* ── aode.c ─────────────────────────────────────────────────────────────── */
void aode_damage(int x, int y, int w, int h);   /* draw this area again soon */
int  aode_launch(const char* cmdline);          /* "/paint.aob args": 0, or -1 if it did not start */
void aode_quit(void);                           /* back to the shell */
void aode_power(int off);                       /* the same, and then the computer restarts, or turns off if off is 1 */

/* ── window.c ───────────────────────────────────────────────────────────── */
#define MAX_WINDOWS 8

typedef struct {
    int id;
    char title[32];
    int minimized, focused;
} wm_info_t;

int  wm_list(wm_info_t* out, int max);          /* in the order they were opened; how many */
void wm_activate(int id);                       /* restore, bring to the front, focus */
void wm_minimize(int id);

/* ── wallpaper.c ────────────────────────────────────────────────────────── */
void wallpaper_init(int width, int height);
void wallpaper_draw(canvas_t* c);

/* ── desktop.c ──────────────────────────────────────────────────────────── */
void desktop_init(int width, int height);       /* the screen; the bar covers its last TASKBAR_HEIGHT rows */
void desktop_draw(canvas_t* c);                 /* everything under the windows */
void desktop_mouse(const mouse_event_t* e);     /* only events that hit no window and no bar */

/* ── icons.c ────────────────────────────────────────────────────────────── */
/* Of the program called name (no ".aob"), 48 or 24 pixels wide, or a sign of 20. 0 if there is none. */
int icon_known(const char* name);                /* there is an icon with this name */
int icon_draw(canvas_t* c, int x, int y, const char* name, int size);

/* ── taskbar.c ──────────────────────────────────────────────────────────── */
void taskbar_init(int width, int height);
void taskbar_draw(canvas_t* c);                 /* over the windows: the bar and its open menu */
int  taskbar_mouse(const mouse_event_t* e);     /* gets every event first; 1 if it was for the bar */
int  taskbar_key(uint8_t key);                  /* the same for a key: 1 while its menu is open */
void taskbar_tick(void);                        /* many times a second: damage what changed */

/* ── layout.c ──────────────────────────────────────────────────────────── */
void layout_init(void);                         /* English */
void layout_switch(void);
int  layout_bulgarian(void);
uint8_t layout_key(uint8_t key);                /* what the key types in this language */
char layout_latin(char letter);                 /* the Latin letter on the same key */

/* ── config.c ───────────────────────────────────────────────────────────── */
typedef struct {
    int boot;                   /* start the desktop at boot */
    uint32_t color;             /* wallpaper */
    int dark;                   /* windows */
} aode_config_t;

extern aode_config_t aode_config;
void aode_config_load(void);    /* defaults for what the file does not say */
int  aode_config_save(void);    /* 0, or -1 */

#endif
