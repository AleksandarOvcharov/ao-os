/* The start menu, above the bar */
#include "../aode_internal.h"
#include "apps.h"
#include "string.h"

#define MENU_W   160
#define ITEM_H   20

static int bar_y, menu_open;
static int hot;                         /* the item under the pointer, or -1 */

/* The menu: the bundled programs, then "Exit to shell". */
static int menu_items(void) { return app_count + 1; }
static int menu_h(void) { return menu_items() * ITEM_H + 6; }
static int menu_y(void) { return bar_y - menu_h(); }

void menu_init(int y) {
    bar_y = y;
    menu_open = 0;
}

int menu_is_open(void) { return menu_open; }

int menu_has(int x, int y) { return menu_open && x < MENU_W && y >= menu_y() && y < bar_y; }

void menu_draw(canvas_t* c) {
    if (!menu_open) return;
    canvas_box(c, 0, menu_y(), MENU_W, menu_h(), 0);
    for (int i = 0; i < menu_items(); i++) {
        int y = menu_y() + 3 + i * ITEM_H, last = i == app_count;
        if (i == hot) canvas_fill(c, 3, y, MENU_W - 6, ITEM_H, C_TITLE);
        const char* s = last ? "Exit to shell" : apps[i].name;
        int len = (int)strlen(s);
        canvas_label(c, 12, y + 2, s, last ? len : len - 4, i == hot ? C_TITLE_TEXT : C_TEXT);     /* without ".aob" */
        if (last) canvas_fill(c, 3, y, MENU_W - 6, 1, C_SHADOW);
    }
}

void menu_show(int open) {
    if (open == menu_open) return;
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
    menu_show(0);
    if (item == app_count) { aode_quit(); return; }
    char path[64];
    path[0] = '/';
    strncpy(path + 1, apps[item].name, sizeof path - 2);
    path[sizeof path - 1] = '\0';
    aode_launch(path);
}

void menu_point(int x, int y) {
    if (!menu_open) return;
    int now = menu_has(x, y) ? item_at(x, y) : -1;
    if (now == hot) return;
    hot = now;
    aode_damage(0, menu_y(), MENU_W, menu_h());
}

void menu_press(int x, int y) {
    if (item_at(x, y) >= 0) choose(item_at(x, y));
}
