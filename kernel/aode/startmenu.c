/* The start menu and its search: the programs whose name has what was typed */
#include "bar.h"
#include "apps.h"
#include "keyboard.h"
#include "string.h"

#define MENU_X 4
#define MENU_W 250
#define ITEM_H 26
#define EDGE   6
#define MAX_ITEMS 32
#define MAX_QUERY 40

enum { EXIT = -1, WEB = -2 };           /* items that are not a program */

static int bar_y, is_open, hot;         /* hot: the chosen item, or -1 */
static int items[MAX_ITEMS], count;     /* numbers in apps[], EXIT or WEB */
static char query[MAX_QUERY + 1];

static int menu_h(void) { return count * ITEM_H + 2 * EDGE; }
static int menu_y(void) { return bar_y - 4 - menu_h(); }

static int begins(const char* s, const char* part) {
    while (*part && (*s | 32) == (*part | 32)) { s++; part++; }
    return !*part;
}

static int has(const char* s, const char* part) {
    while (*s && !begins(s, part)) s++;
    return *s || !*part;
}

static void app_name(char* out, int size, int item) {
    int len = (int)strlen(apps[item].name) - 4;         /* without ".aob" */
    if (len > size - 1) len = size - 1;
    memcpy(out, apps[item].name, (size_t)len);
    out[len] = '\0';
}

static void damage(void) {              /* from the old or new top of the menu to the end of the search field */
    aode_damage(MENU_X, menu_y(), MENU_W, menu_h());
    aode_damage(0, bar_y, SEARCH_X + SEARCH_W, TASKBAR_HEIGHT);
}

static void find(void) {
    if (is_open) damage();
    count = 0;
    for (int first = 1; first >= 0; first--)    /* those that begin with it are first */
        for (int i = 0; i < app_count && count < MAX_ITEMS - 1; i++) {
            char name[32];
            app_name(name, sizeof name, i);
            if (has(name, query) && begins(name, query) == first) items[count++] = i;
        }
    if (has("Exit to shell", query)) items[count++] = EXIT;
    if (!count) items[count++] = WEB;
    hot = query[0] ? 0 : -1;
    damage();
}

void menu_init(int y) { bar_y = y; is_open = 0; query[0] = '\0'; }
int menu_is_open(void) { return is_open; }
const char* menu_query(void) { return query; }

void menu_close(void) {
    if (!is_open) return;
    damage();
    is_open = 0;
    query[0] = '\0';
}

void menu_toggle(void) {
    if (is_open) { menu_close(); return; }
    find();
    is_open = 1;
}

void menu_draw(canvas_t* c) {
    if (!is_open) return;
    canvas_tint(c, MENU_X, menu_y(), MENU_W, menu_h(), C_BAR, 244);
    for (int i = 0; i < count; i++) {
        int y = menu_y() + EDGE + i * ITEM_H;
        char name[32];
        if (i == hot) canvas_fill(c, MENU_X + EDGE, y, MENU_W - 2 * EDGE, ITEM_H, C_BAR_LIT);
        if (items[i] == EXIT) {
            if (i) canvas_fill(c, MENU_X + EDGE, y, MENU_W - 2 * EDGE, 1, C_BAR_LIT);
            strcpy(name, "Exit to shell");
        } else if (items[i] == WEB) {
            icon_draw(c, MENU_X + 12, y + 1, "browser", 24);
            strcpy(name, "Search the web");
        } else {
            app_name(name, sizeof name, items[i]);
            if (!icon_draw(c, MENU_X + 12, y + 1, name, 24)) icon_draw(c, MENU_X + 12, y + 1, "terminal", 24);
        }
        canvas_letters(c, MENU_X + 46, y + 4, name, C_BAR_TEXT);
    }
}

static void choose(int i) {
    char line[MAX_QUERY + 40];
    int item = items[i];
    if (item == EXIT) aode_quit();
    else if (item == WEB) {
        strcpy(line, "/browser.aob ");
        strcat(line, query);
        aode_launch(line);
    } else {
        line[0] = '/';
        strncpy(line + 1, apps[item].name, sizeof line - 2);
        line[sizeof line - 1] = '\0';
        aode_launch(line);
    }
    menu_close();
}

static int item_at(int x, int y) {
    int i = y - menu_y() - EDGE;
    return x < MENU_X || x >= MENU_X + MENU_W || i < 0 || i >= count * ITEM_H ? -1 : i / ITEM_H;
}

int menu_mouse(const mouse_event_t* e) {
    if (!is_open || e->y >= bar_y) return 0;
    int i = item_at(e->x, e->y), inside = e->x >= MENU_X && e->x < MENU_X + MENU_W && e->y >= menu_y();
    if (e->type == MOVED && i >= 0 && i != hot) { hot = i; damage(); }
    if (e->type == PRESSED && !inside) { menu_close(); return 0; }      /* and the click does its work there */
    if (e->type == PRESSED && e->button == 1 && i >= 0) choose(i);
    return inside;
}

int menu_key(uint8_t key) {
    if (!is_open) return 0;
    size_t n = strlen(query);
    if (key == 27) menu_close();
    else if (key == '\n' || key == '\r') choose(hot < 0 ? 0 : hot);
    else if (key == KEY_UP || key == KEY_DOWN) {
        hot = key == KEY_DOWN ? (hot + 1) % count : hot <= 0 ? count - 1 : hot - 1;
        damage();
    } else if (key == '\b' && n) { query[n - 1] = '\0'; find(); }
    else if (key >= ' ' && key < 127 && n < MAX_QUERY) { query[n] = (char)key; query[n + 1] = '\0'; find(); }
    return 1;
}
