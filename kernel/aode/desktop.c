/* The icons on the wallpaper */
#include "aode_internal.h"
#include "string.h"
#include "timer.h"

enum { PRESSED = 2 };

#define CELL_W 88
#define CELL_H 72
#define MARGIN 12
#define DOUBLE_CLICK (TIMER_HZ / 2)

static const char* const names[] = { "files", "notepad", "paint", "snake", "settings", "browser" };
#define COUNT (int)(sizeof names / sizeof names[0])

static int per_column;
static int selected;                    /* -1: none */
static uint32_t clicked_at;             /* when it was clicked, 0: a next click is a first one */

void desktop_init(int width, int height) {
    wallpaper_init(width, height);
    per_column = (height - TASKBAR_HEIGHT - MARGIN) / CELL_H;
    if (per_column < 1) per_column = 1;
    selected = -1;
    clicked_at = 0;
}

static int cell_x(int i) { return MARGIN + i / per_column * CELL_W; }
static int cell_y(int i) { return MARGIN + i % per_column * CELL_H; }

/* Black or white, whichever can be read on the wallpaper. */
static uint32_t name_color(void) {
    uint32_t c = aode_config.color;
    return (c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255) > 1500 ? C_TEXT : C_TITLE_TEXT;
}

void desktop_draw(canvas_t* c) {
    wallpaper_draw(c);
    for (int i = 0; i < COUNT; i++) {
        int w = (int)strlen(names[i]) * 8, x = cell_x(i), y = cell_y(i), on = i == selected;
        icon_draw(c, x + (CELL_W - 48) / 2, y, names[i]);
        x += (CELL_W - w) / 2;
        if (on) canvas_fill(c, x - 2, y + 50, w + 4, 16, C_TITLE);
        else canvas_text(c, x + 1, y + 51, names[i], name_color() ^ 0xFFFFFF, NO_COLOR);       /* a shadow */
        canvas_text(c, x, y + 50, names[i], on ? C_TITLE_TEXT : name_color(), NO_COLOR);
    }
}

static int icon_at(int x, int y) {
    for (int i = 0; i < COUNT; i++) {
        int dx = x - cell_x(i), dy = y - cell_y(i);
        if (dx >= 8 && dx < CELL_W - 8 && dy >= 0 && dy < 66) return i;
    }
    return -1;
}

static void select_icon(int i) {
    if (i == selected) return;
    if (selected >= 0) aode_damage(cell_x(selected), cell_y(selected), CELL_W, CELL_H);
    if (i >= 0) aode_damage(cell_x(i), cell_y(i), CELL_W, CELL_H);
    selected = i;
}

void desktop_mouse(const mouse_event_t* e) {
    if (e->type != PRESSED || e->button != 1) return;
    int i = icon_at(e->x, e->y);
    uint32_t now = timer_get_ticks();
    if (i >= 0 && i == selected && clicked_at && now - clicked_at <= DOUBLE_CLICK) {
        clicked_at = 0;
        char path[32] = "/";
        strcat(path, names[i]);
        strcat(path, ".aob");
        aode_launch(path);
        return;
    }
    select_icon(i);
    clicked_at = now;
}
