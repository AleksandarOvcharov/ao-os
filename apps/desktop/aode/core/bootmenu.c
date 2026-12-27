/* The boot menu, on the desktop's wallpaper: include/ao/bootmenu.h. It starts what is chosen by itself after a few
 * seconds, unless somebody presses a key. */
#include "ao.h"
#include "ao/bootmenu.h"
#include "../aode_internal.h"
#include "../draw/termfont.h"
#include "keyboard.h"
#include "string.h"
#include "stdlib.h"

#define PANEL_W 340
#define ROW_H   56
#define ROWS_AT 52              /* from the top of the panel */
#define WAIT    5               /* seconds */
#define PANEL_H (ROWS_AT + ROWS * ROW_H + 28)

enum { SHELL, DESKTOP, INSTALL, SCREEN, ROWS };
static const struct { const char *icon, *name, *what; } rows[ROWS] = {
    { "terminal", "Command line", "Type commands, as in MS-DOS" },
    { "program", "Desktop", "Windows, icons and the mouse" },
    { "files", "Install AO OS", "Then files stay after a restart" },
    { "settings", "Screen", "" },
};
static const struct { int w, h; } screens[] = MENU_SCREENS;

static int w, h, left, top, count;      /* the screen, the panel, and how many rows there are */
static int at, now, wanted;             /* the chosen row; the resolution, and the one to change to */
static int seconds;                     /* until it starts by itself; 0: it waits */

static char* add(char* to, const char* s) { strcpy(to, s); return to + strlen(to); }

static void screen_text(char* out, int i) {
    ao_itoa(screens[i].w, out);
    out = add(out + strlen(out), " x ");
    ao_itoa(screens[i].h, out);
}

static void draw_row(canvas_t* c, int i) {
    int y = top + ROWS_AT + i * ROW_H, on = i == at;
    char name[48], *end = add(name, rows[i].name);
    const char* what = rows[i].what;
    canvas_tint(c, left, y, PANEL_W, ROW_H - 6, on ? C_TITLE : 0x0C1024, on ? 235 : 150);
    icon_draw(c, left + 14, y + 13, rows[i].icon, 24);
    if (i == SCREEN) {
        screen_text(add(end, on ? "  < " : "  "), wanted);
        if (on) add(name + strlen(name), " >");
        what = wanted == now ? "Left and right change it" : "Enter: restart with it";
    }
    canvas_letters(c, left + 52, y + 7, name, 0xFFFFFF);
    canvas_text(c, left + 52, y + 27, what, on ? 0xFFFFFF : 0xB8C0DC, NO_COLOR);
}

static void draw_strip(canvas_t* c) {
    char text[48] = "Enter starts it";
    wallpaper_draw(c);
    canvas_date(c, left, top, "Start AO OS", 0xFFFFFF);
    for (int i = 0; i < count; i++) draw_row(c, i);
    if (seconds) { char* p = add(text, "Starts by itself in "); ao_itoa(seconds, p); add(p + strlen(p), " s"); }
    canvas_text(c, left, top + ROWS_AT + count * ROW_H + 4, text, 0xFFFFFF, NO_COLOR);
}

static void draw(int x, int y, int width, int height) {
    static uint32_t strip[16 * 1920];
    for (int done = 0; done < height; done += 16) {
        canvas_t c = { strip, x, y + done, width, height - done < 16 ? height - done : 16 };
        draw_strip(&c);
        ao_blit(c.x, c.y, c.w, c.h, strip);
    }
}

static void turn(int by) {
    if (at == SCREEN && wanted + by >= 0 && wanted + by < MENU_SCREENS_COUNT) wanted += by;
}

static void choose(void) {
    if (at == SCREEN && wanted == now) return;
    ao_exit(at == SCREEN ? MENU_SCREEN + wanted : at == SHELL ? MENU_SHELL : at == DESKTOP ? MENU_DESKTOP : MENU_INSTALL);
}

static void press(int key) {
    if (key == KEY_UP && at) at--;
    if (key == KEY_DOWN && at < count - 1) at++;
    if (key == KEY_LEFT) turn(-1);
    if (key == KEY_RIGHT) turn(1);
    if (key == '\n') choose();
}

/* 1: it was for the menu */
static int mouse(const ao_mouse_event_t* e) {
    int i = (e->y - top - ROWS_AT) / ROW_H, inside = e->x >= left && e->x < left + PANEL_W && e->y >= top + ROWS_AT && i < count;
    if (!inside || e->type != AO_MOUSE_PRESSED || e->button != AO_MOUSE_LEFT) return 0;
    at = i;
    if (i != SCREEN) choose();
    else if (e->y < top + ROWS_AT + i * ROW_H + 26) turn(e->x < left + 52 + 13 * TERM_CELL_W ? -1 : 1);
    else choose();
    return 1;
}

void bootmenu(void) {
    ao_screen_t s;
    if (ao_argc() < 5 || ao_screen(&s) != 0 || s.width > 1920) ao_exit(1);
    w = s.width;
    h = s.height;
    state.color = (uint32_t)atoi(ao_argv(3));
    at = atoi(ao_argv(2)) == MENU_DESKTOP ? DESKTOP : SHELL;
    now = -1;
    for (int i = 0; i < MENU_SCREENS_COUNT; i++) if (screens[i].w == w && screens[i].h == h) now = i;
    wanted = now;
    count = ao_argv(4)[0] == '1' && now >= 0 ? ROWS : SCREEN;
    left = w / 20 < 16 ? 16 : w / 20;
    top = (h - PANEL_H) / 2;
    wallpaper_init(w, h);
    seconds = WAIT;
    draw(0, 0, w, h);
    for (int since = ao_uptime(); ; ao_sleep_ticks(1)) {
        ao_mouse_event_t e;
        int key = ao_getkey(), changed = 0;
        if (key) press(key);
        else if (ao_mouse_event(&e) == 1) changed = mouse(&e);
        if (key || changed) { seconds = 0; changed = 1; }
        else if (seconds && ao_uptime() - since >= 100) {
            since += 100;
            changed = 1;
            if (--seconds == 0) choose();
        }
        if (changed) draw(left, top + ROWS_AT, PANEL_W, PANEL_H - ROWS_AT);
    }
}
