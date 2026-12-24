/* Stand-ins for desktop.c, taskbar.c and config.c, so that AODE links without
 * them. A real function of the same name replaces each of these. */
#include "aode_internal.h"

#define WEAK __attribute__((weak))

static int screen_w, screen_h;

WEAK void desktop_init(int width, int height) { screen_w = width; screen_h = height; }
WEAK void desktop_draw(canvas_t* c) { canvas_fill(c, 0, 0, screen_w, screen_h, C_DESKTOP); }
WEAK void desktop_mouse(const mouse_event_t* e) { (void)e; }

WEAK void taskbar_init(int width, int height) { screen_w = width; screen_h = height; }
WEAK void taskbar_draw(canvas_t* c) { canvas_fill(c, 0, screen_h - TASKBAR_HEIGHT, screen_w, TASKBAR_HEIGHT, C_FACE); }
WEAK int  taskbar_mouse(const mouse_event_t* e) { return e->y >= screen_h - TASKBAR_HEIGHT; }
WEAK int  taskbar_key(uint8_t key) { (void)key; return 0; }
WEAK void taskbar_tick(void) {}

WEAK aode_config_t aode_config = { 0, C_DESKTOP, 0 };
WEAK void aode_config_load(void) {}
WEAK int  aode_config_save(void) { return -1; }
