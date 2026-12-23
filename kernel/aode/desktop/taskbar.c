/* The bar at the bottom: the start button, a button per window, the clock */
#include "../aode_internal.h"
#include "fs.h"
#include "keyboard.h"
#include "rtc.h"
#include "string.h"
#include "timer.h"

enum { MOVED = 1, PRESSED, RELEASED };

#define START_W  56
#define CLOCK_W  56
#define KEYB_W   28                      /* which letters the keyboard has */
#define BUTTON_H (TASKBAR_HEIGHT - 6)
#define WINDOWS_X (START_W + 8)

static int screen_w, screen_h, bar_y;
static wm_info_t wins[MAX_WINDOWS];     /* what the bar shows; taskbar_tick() keeps it up to date */
static int nwins;
static char clock_text[6];
static char notice[40];                 /* shown instead of the window buttons, if not empty */
static uint32_t noticed_at;
static int bulgarian;                   /* what the bar shows */
static uint32_t last_read;               /* ticks when the clock was read */
static int pressed_here;                /* a button went down on the bar: the rest until its release is ours */

static int button_w(void) {
    int w = nwins ? (screen_w - WINDOWS_X - CLOCK_W - KEYB_W - 8) / nwins : 0;
    return w > 160 ? 160 : w;
}

static int keyb_x(void) { return screen_w - CLOCK_W - KEYB_W - 6; }

void taskbar_init(int width, int height) {
    screen_w = width;
    screen_h = height;
    bar_y = height - TASKBAR_HEIGHT;
    nwins = 0;
    notice[0] = clock_text[0] = '\0';
    last_read = timer_get_ticks() - TIMER_HZ;
    pressed_here = 0;
    menu_init(bar_y);
}

void taskbar_draw(canvas_t* c) {
    int y = bar_y + 3;
    canvas_box(c, 0, bar_y, screen_w, TASKBAR_HEIGHT, 0);
    canvas_box(c, 3, y, START_W, BUTTON_H, menu_is_open());
    canvas_text(c, 3 + (START_W - 5 * 8) / 2, y + 3, "Start", C_TEXT, NO_COLOR);

    int w = notice[0] ? 0 : button_w();
    for (int i = 0; w && i < nwins; i++) {
        int x = WINDOWS_X + i * w;
        canvas_box(c, x, y, w - 3, BUTTON_H, wins[i].focused);
        canvas_label(c, x + 6, y + 3, wins[i].title, (w - 15) / 8, C_TEXT);
    }

    canvas_text(c, WINDOWS_X + 6, y + 3, notice, C_TEXT, NO_COLOR);

    canvas_box(c, keyb_x(), y, KEYB_W, BUTTON_H, 0);
    canvas_text(c, keyb_x() + 6, y + 3, bulgarian ? "\xC1\xC3" : "EN", C_TEXT, NO_COLOR);      /* BG in Cyrillic */
    canvas_box(c, screen_w - CLOCK_W - 3, y, CLOCK_W, BUTTON_H, 1);
    canvas_text(c, screen_w - CLOCK_W - 3 + (CLOCK_W - 5 * 8) / 2, y + 3, clock_text, C_TEXT, NO_COLOR);
    menu_draw(c);
}

static void damage_bar(void) { aode_damage(0, bar_y, screen_w, TASKBAR_HEIGHT); }

void taskbar_say(const char* text) {
    strncpy(notice, text, sizeof notice - 1);
    noticed_at = timer_get_ticks();
    damage_bar();
}

static void press_bar(int x) {
    if (x < 3 + START_W) { menu_show(!menu_is_open()); return; }
    menu_show(0);
    if (x >= keyb_x() && x < keyb_x() + KEYB_W) { keyboard_set_bulgarian(!bulgarian); return; }
    if (notice[0]) { notice[0] = '\0'; damage_bar(); return; }     /* the buttons are under it */
    int w = button_w(), i = x >= WINDOWS_X && w ? (x - WINDOWS_X) / w : nwins;
    if (i >= nwins) return;
    if (wins[i].focused) wm_minimize(wins[i].id);
    else wm_activate(wins[i].id);
}

int taskbar_mouse(const mouse_event_t* e) {
    int on_bar = e->y >= bar_y, on_menu = menu_has(e->x, e->y);

    if (e->type == MOVED) menu_point(e->x, e->y);
    if (pressed_here) {
        if (e->type == RELEASED && !e->buttons) pressed_here = 0;
        return 1;
    }
    if (!on_bar && !on_menu) {
        if (e->type == PRESSED) menu_show(0);      /* and the click does its work there */
        return 0;
    }
    if (e->type == PRESSED) {
        pressed_here = 1;
        if (e->button == 1) {
            if (on_bar) press_bar(e->x);
            else menu_press(e->x, e->y);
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
        damage_bar();
    }
    if (bulgarian != keyboard_bulgarian()) { bulgarian = !bulgarian; damage_bar(); }
    if (notice[0] && timer_get_ticks() - noticed_at >= 3 * TIMER_HZ) { notice[0] = '\0'; damage_bar(); }
    if (timer_get_ticks() - last_read >= TIMER_HZ) {
        last_read = timer_get_ticks();
        every_second();
    }
}
