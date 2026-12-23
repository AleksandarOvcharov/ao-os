/* The bar at the bottom: the start button and its menu, a button per window, the clock */
#include "../aode_internal.h"
#include "apps.h"
#include "fs.h"
#include "rtc.h"
#include "string.h"
#include "timer.h"

enum { MOVED = 1, PRESSED, RELEASED };

#define START_W  56
#define CLOCK_W  56
#define BUTTON_H (TASKBAR_HEIGHT - 6)
#define WINDOWS_X (START_W + 8)
#define MENU_W   160
#define ITEM_H   20

static int screen_w, screen_h, bar_y;
static wm_info_t wins[MAX_WINDOWS];     /* what the bar shows; taskbar_tick() keeps it up to date */
static int nwins;
static char clock_text[6];
static uint32_t last_read;               /* ticks when the clock was read */
static int menu_open, hot;              /* hot: the item under the pointer, or -1 */
static int pressed_here;                /* a button went down on the bar: the rest until its release is ours */

/* The menu: the bundled programs, then "Exit to shell". */
static int menu_items(void) { return app_count + 1; }
static int menu_h(void) { return menu_items() * ITEM_H + 6; }
static int menu_y(void) { return bar_y - menu_h(); }

static int button_w(void) {
    int w = nwins ? (screen_w - WINDOWS_X - CLOCK_W - 8) / nwins : 0;
    return w > 160 ? 160 : w;
}

void taskbar_init(int width, int height) {
    screen_w = width;
    screen_h = height;
    bar_y = height - TASKBAR_HEIGHT;
    nwins = 0;
    clock_text[0] = '\0';
    last_read = timer_get_ticks() - TIMER_HZ;
    menu_open = pressed_here = 0;
}

/* Text cut to max characters. */
static void label(canvas_t* c, int x, int y, const char* s, int max, uint32_t fg) {
    char cut[40];
    if (max > (int)sizeof cut - 1) max = sizeof cut - 1;
    int n = 0;
    while (n < max && s[n]) { cut[n] = s[n]; n++; }
    cut[n] = '\0';
    canvas_text(c, x, y, cut, fg, NO_COLOR);
}

static void draw_menu(canvas_t* c) {
    canvas_box(c, 0, menu_y(), MENU_W, menu_h(), 0);
    for (int i = 0; i < menu_items(); i++) {
        int y = menu_y() + 3 + i * ITEM_H, last = i == app_count;
        if (i == hot) canvas_fill(c, 3, y, MENU_W - 6, ITEM_H, C_TITLE);
        const char* s = last ? "Exit to shell" : apps[i].name;
        int len = (int)strlen(s);
        label(c, 12, y + 2, s, last ? len : len - 4, i == hot ? C_TITLE_TEXT : C_TEXT);     /* without ".aob" */
        if (last) canvas_fill(c, 3, y, MENU_W - 6, 1, C_SHADOW);
    }
}

void taskbar_draw(canvas_t* c) {
    int y = bar_y + 3;
    canvas_box(c, 0, bar_y, screen_w, TASKBAR_HEIGHT, 0);
    canvas_box(c, 3, y, START_W, BUTTON_H, menu_open);
    canvas_text(c, 3 + (START_W - 5 * 8) / 2, y + 3, "Start", C_TEXT, NO_COLOR);

    int w = button_w();
    for (int i = 0; i < nwins; i++) {
        int x = WINDOWS_X + i * w;
        canvas_box(c, x, y, w - 3, BUTTON_H, wins[i].focused);
        label(c, x + 6, y + 3, wins[i].title, (w - 15) / 8, C_TEXT);
    }

    canvas_box(c, screen_w - CLOCK_W - 3, y, CLOCK_W, BUTTON_H, 1);
    canvas_text(c, screen_w - CLOCK_W - 3 + (CLOCK_W - 5 * 8) / 2, y + 3, clock_text, C_TEXT, NO_COLOR);
    if (menu_open) draw_menu(c);
}

static void show_menu(int open) {
    menu_open = open;
    hot = -1;
    aode_damage(0, menu_y(), MENU_W, menu_h() + TASKBAR_HEIGHT);
}

/* The menu item at a place, or -1. */
static int item_at(int x, int y) {
    int i = y - menu_y() - 3;
    return x < 3 || x >= MENU_W - 3 || i < 0 || i >= menu_items() * ITEM_H ? -1 : i / ITEM_H;
}

static void choose(int item) {
    show_menu(0);
    if (item == app_count) { aode_quit(); return; }
    char path[64];
    path[0] = '/';
    strncpy(path + 1, apps[item].name, sizeof path - 2);
    path[sizeof path - 1] = '\0';
    aode_launch(path);
}

static void press_bar(int x) {
    if (x < 3 + START_W) { show_menu(!menu_open); return; }
    if (menu_open) show_menu(0);
    int w = button_w(), i = x >= WINDOWS_X && w ? (x - WINDOWS_X) / w : nwins;
    if (i >= nwins) return;
    if (wins[i].focused) wm_minimize(wins[i].id);
    else wm_activate(wins[i].id);
}

int taskbar_mouse(const mouse_event_t* e) {
    int on_bar = e->y >= bar_y, on_menu = menu_open && e->x < MENU_W && e->y >= menu_y() && !on_bar;

    if (menu_open && e->type == MOVED) {
        int now = on_menu ? item_at(e->x, e->y) : -1;
        if (now != hot) {
            hot = now;
            aode_damage(0, menu_y(), MENU_W, menu_h());
        }
    }
    if (pressed_here) {
        if (e->type == RELEASED && !e->buttons) pressed_here = 0;
        return 1;
    }
    if (!on_bar && !on_menu) {
        if (menu_open && e->type == PRESSED) show_menu(0);      /* and the click does its work there */
        return 0;
    }
    if (e->type == PRESSED) {
        pressed_here = 1;
        if (e->button == 1) {
            if (on_bar) press_bar(e->x);
            else if (item_at(e->x, e->y) >= 0) choose(item_at(e->x, e->y));
        }
    }
    return 1;
}

/* Once a second: the clock, and the settings file, which a program may have changed. */
static void every_second(void) {
    rtc_time_t t;
    rtc_read(&t);
    char now[6] = { (char)('0' + t.hour / 10), (char)('0' + t.hour % 10), ':',
                    (char)('0' + t.minute / 10), (char)('0' + t.minute % 10), '\0' };
    if (strcmp(now, clock_text) != 0) {
        strcpy(clock_text, now);
        aode_damage(screen_w - CLOCK_W - 3, bar_y, CLOCK_W, TASKBAR_HEIGHT);
    }
    if (!fs_try_lock()) return;                 /* the disk is busy: in a second, then */
    uint32_t color = aode_config.color;
    aode_config_load();
    fs_unlock();
    if (aode_config.color != color) aode_damage(0, 0, screen_w, screen_h);
}

void taskbar_tick(void) {
    wm_info_t now[MAX_WINDOWS];
    int n = wm_list(now, MAX_WINDOWS);
    if (n != nwins || memcmp(now, wins, (size_t)n * sizeof now[0]) != 0) {
        memcpy(wins, now, (size_t)n * sizeof now[0]);
        nwins = n;
        aode_damage(0, bar_y, screen_w, TASKBAR_HEIGHT);
    }
    if (timer_get_ticks() - last_read >= TIMER_HZ) {
        last_read = timer_get_ticks();
        every_second();
    }
}
