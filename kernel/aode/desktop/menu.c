/* The start menu, above the bar: the programs that can be used from it, the terminal, and the ways out */
#include "../aode_internal.h"
#include "aob.h"
#include "apps.h"
#include "keyboard.h"
#include "string.h"
#include "system.h"

#define MENU_W   160
#define ITEM_H   20
#define MAX_ITEMS 24

typedef struct {
    const char* text;
    void (*run)(void);                  /* 0: a program, and text is its file */
    int line;                           /* a line above it */
} item_t;

static item_t items[MAX_ITEMS];
static int count, bar_y, menu_open;
static int hot;                         /* the item under the pointer, or -1 */

static int menu_h(void) { return count * ITEM_H + 6; }
static int menu_y(void) { return bar_y - menu_h(); }

static void restart(void) { aode_quit_then(system_reboot); }
static void shut_down(void) { aode_quit_then(system_shutdown); }

static void add(const char* text, void (*run)(void), int line) {
    if (count < MAX_ITEMS) items[count++] = (item_t){ text, run, line };
}

void menu_init(int y) {
    bar_y = y;
    menu_open = count = 0;
    for (int i = 0; i < app_count && count < MAX_ITEMS - 6; i++) {
        aob_header_t h;
        memcpy(&h, apps[i].data, sizeof h);
        if (h.flags & AOB_FLAG_WINDOW) add(apps[i].name, 0, 0);
    }
    add("fm.aob", 0, 0);                /* the rest print something and end: they are for the terminal */
    add("Terminal", termwin_show, 1);
    add("New terminal", termwin_new, 0);
    add("Exit to shell", aode_quit, 1);
    add("Restart", restart, 0);
    add("Shut down", shut_down, 0);
}

int menu_is_open(void) { return menu_open; }

int menu_has(int x, int y) { return menu_open && x < MENU_W && y >= menu_y() && y < bar_y; }

void menu_draw(canvas_t* c) {
    if (!menu_open) return;
    canvas_box(c, 0, menu_y(), MENU_W, menu_h(), 0);
    for (int i = 0; i < count; i++) {
        int y = menu_y() + 3 + i * ITEM_H, len = (int)strlen(items[i].text);
        if (i == hot) canvas_fill(c, 3, y, MENU_W - 6, ITEM_H, C_TITLE);
        canvas_label(c, 12, y + 2, items[i].text, items[i].run ? len : len - 4, i == hot ? C_TITLE_TEXT : C_TEXT);     /* without ".aob" */
        if (items[i].line) canvas_fill(c, 3, y, MENU_W - 6, 1, C_SHADOW);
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
    return x < 3 || x >= MENU_W - 3 || i < 0 || i >= count * ITEM_H ? -1 : i / ITEM_H;
}

static void choose(int item) {
    menu_show(0);
    if (items[item].run) { items[item].run(); return; }
    char path[64];
    path[0] = '/';
    strncpy(path + 1, items[item].text, sizeof path - 2);
    path[sizeof path - 1] = '\0';
    aode_launch(path);
}

static void mark(int item) {
    if (item == hot) return;
    hot = item;
    aode_damage(0, menu_y(), MENU_W, menu_h());
}

void menu_point(int x, int y) {
    if (menu_open) mark(menu_has(x, y) ? item_at(x, y) : -1);
}

void menu_key(uint8_t key) {
    if (key == KEY_DOWN) mark((hot + 1) % count);
    else if (key == KEY_UP) mark(hot > 0 ? hot - 1 : count - 1);
    else if (key == '\n' && hot >= 0) choose(hot);
    else if (key == 27) menu_show(0);
}

void menu_press(int x, int y) {
    if (item_at(x, y) >= 0) choose(item_at(x, y));
}
