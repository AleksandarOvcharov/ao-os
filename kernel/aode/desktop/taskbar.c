/* The bar at the bottom: start, search, a button for each open window, and the tray */
#include "bar.h"
#include "fs.h"
#include "string.h"
#include "timer.h"
#include "utf8.h"

#define WINDOWS_X (SEARCH_X + SEARCH_W + 8)
#define BUTTON_W  168

static int screen_w, screen_h, bar_y;
static wm_info_t wins[MAX_WINDOWS];     /* what the bar shows; taskbar_tick() keeps it up to date */
static int nwins;
static uint32_t last_second;
static int pressed_here;                /* a button went down on the bar: the rest until its release is ours */

static int button_w(void) {
    int w = nwins ? (tray_x() - WINDOWS_X - 6) / nwins : 0;
    return w > BUTTON_W ? BUTTON_W : w;
}

void taskbar_init(int width, int height) {
    screen_w = width;
    screen_h = height;
    bar_y = height - TASKBAR_HEIGHT;
    nwins = 0;
    last_second = timer_get_ticks() - TIMER_HZ;
    pressed_here = 0;
    menu_init(bar_y);
    tray_init(width, bar_y);
}

/* The end of text with more than max characters is cut, or its beginning if tail is 1. */
static void label(canvas_t* c, int x, int y, const char* s, int max, int tail, uint32_t fg) {
    char cut[128];
    int len = (int)strlen(s), more = utf8_count(s, len) - max;
    if (max <= 0) return;
    if (tail && more > 0) s += utf8_bytes(s, len, more);
    int n = utf8_cut(s, sizeof cut - 1);
    n = utf8_bytes(s, n, max);
    memcpy(cut, s, (size_t)n);
    cut[n] = '\0';
    canvas_letters(c, x, y, cut, fg);
}

static void draw_search(canvas_t* c) {
    int y = bar_y + 5, open = menu_is_open();
    const char* query = menu_query();
    int room = (SEARCH_W - 44) / 9, len = utf8_count(query, (int)strlen(query));
    canvas_tint(c, SEARCH_X, y, SEARCH_W, TASKBAR_HEIGHT - 10, C_BAR_LIT, open ? 255 : 170);
    if (open) canvas_fill(c, SEARCH_X, y + TASKBAR_HEIGHT - 12, SEARCH_W, 2, C_BAR_LINE);
    icon_draw(c, SEARCH_X + 7, y + 5, "search", 20);
    if (!open) canvas_letters(c, SEARCH_X + 34, y + 6, "Search", C_BAR_DIM);
    label(c, SEARCH_X + 34, y + 6, query, room, 1, C_BAR_TEXT);
    if (open) canvas_fill(c, SEARCH_X + 34 + 9 * (len < room ? len : room), y + 7, 2, 16, C_BAR_TEXT);
}

void taskbar_draw(canvas_t* c) {
    menu_draw(c);
    canvas_tint(c, 0, bar_y, screen_w, TASKBAR_HEIGHT, C_BAR, BAR_CLEAR);
    if (menu_is_open()) canvas_fill(c, 4, bar_y + 4, START_W - 8, TASKBAR_HEIGHT - 8, C_BAR_LIT);
    canvas_letters(c, (START_W - 18) / 2, bar_y + 3, "AO", 0x6CC7FF);
    canvas_letters(c, (START_W - 18) / 2, bar_y + 18, "OS", 0xFF7FB0);
    draw_search(c);

    int w = button_w();
    for (int i = 0; i < nwins; i++) {
        int x = WINDOWS_X + i * w;
        if (wins[i].focused) canvas_fill(c, x, bar_y + 3, w - 4, TASKBAR_HEIGHT - 6, C_BAR_LIT);
        if (!icon_draw(c, x + 7, bar_y + 7, wins[i].icon, 24)) icon_draw(c, x + 7, bar_y + 7, "program", 24);
        label(c, x + 37, bar_y + 11, wins[i].title, (w - 45) / 9, 0, wins[i].minimized ? C_BAR_DIM : C_BAR_TEXT);
        int line = wins[i].focused ? w - 4 : 16;        /* a short line: open, but not in front */
        canvas_fill(c, x + (w - 4 - line) / 2, bar_y + TASKBAR_HEIGHT - 3, line, 3, wins[i].focused ? C_BAR_LINE : C_BAR_DIM);
    }
    tray_draw(c);
}

static void press_bar(int x) {
    if (x >= tray_x()) { menu_close(); tray_press(x); return; }
    tray_press(-1);
    if (x < START_W) { menu_press_start(); return; }
    if (x >= SEARCH_X && x < SEARCH_X + SEARCH_W) { menu_show(1); return; }
    menu_close();
    int w = button_w(), i = x >= WINDOWS_X && w ? (x - WINDOWS_X) / w : nwins;
    if (i >= nwins) return;
    if (wins[i].focused) wm_minimize(wins[i].id);
    else wm_activate(wins[i].id);
}

int taskbar_mouse(const mouse_event_t* e) {
    if (pressed_here) {
        if (e->type == RELEASED && !e->buttons) pressed_here = 0;
        return 1;
    }
    int on_bar = e->y >= bar_y;
    if (e->type == PRESSED && (calendar_press(e->x, e->y) || tray_volume(e->x, e->y))) { pressed_here = 1; return 1; }
    if (e->type == PRESSED && !on_bar) tray_press(-1);
    if (!menu_mouse(e) && !on_bar) return 0;
    if (e->type == PRESSED) {
        pressed_here = 1;
        if (on_bar && e->button == 1) press_bar(e->x);
    }
    return 1;
}

/* The settings file, which a program may have changed. */
static void read_settings(void) {
    if (!fs_try_lock()) return;                 /* the disk is busy: in a second, then */
    uint32_t color = aode_config.color;
    int dark = aode_config.dark;
    aode_config_load();
    fs_unlock();
    if (aode_config.color != color || aode_config.dark != dark) aode_damage(0, 0, screen_w, screen_h);
}

void taskbar_tick(void) {
    wm_info_t now[MAX_WINDOWS];
    int n = wm_list(now, MAX_WINDOWS);
    if (n != nwins || memcmp(now, wins, (size_t)n * sizeof now[0]) != 0) {
        memcpy(wins, now, (size_t)n * sizeof now[0]);
        nwins = n;
        aode_damage(0, bar_y, screen_w, TASKBAR_HEIGHT);
    }
    tray_tick();
    if (timer_get_ticks() - last_second >= TIMER_HZ) {
        last_second = timer_get_ticks();
        tray_second();
        read_settings();
    }
}
