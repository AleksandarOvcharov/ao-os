/* The menu of the right button on the wallpaper */
#include "wm.h"
#include "bar.h"
#include "keyboard.h"
#include "string.h"

#define ITEM_H 26
#define EDGE   6
#define MENU_W 220

static const char* const items[] = { "Terminal", "Files", "Change the color", "Save a picture", "Only the clock" };
enum { TERMINAL, FILES, COLOR, PICTURE, CLOCK, COUNT };
#define MENU_H (COUNT * ITEM_H + 2 * EDGE)

static int is_open, left, top, hot;     /* hot: the chosen item, or -1 */
static int screen_w, screen_h;
static int pressed_here;                /* the rest until the button's release is ours */

static void damage(void) { aode_damage(left, top, MENU_W, MENU_H); }

void popup_open(int x, int y, int w, int h) {
    popup_close();
    left = x + MENU_W > w ? w - MENU_W : x;
    top = y + MENU_H > h - TASKBAR_HEIGHT ? h - TASKBAR_HEIGHT - MENU_H : y;
    screen_w = w;
    screen_h = h;
    hot = -1;
    is_open = 1;
    damage();
}

void popup_close(void) {
    if (is_open) damage();
    is_open = pressed_here = 0;
}

void popup_draw(canvas_t* c) {
    if (!is_open) return;
    canvas_tint(c, left, top, MENU_W, MENU_H, C_BAR, 244);
    for (int i = 0; i < COUNT; i++) {
        int y = top + EDGE + i * ITEM_H;
        if (i == hot) canvas_fill(c, left + EDGE, y, MENU_W - 2 * EDGE, ITEM_H, C_BAR_LIT);
        canvas_letters(c, left + 18, y + 4, items[i], C_BAR_TEXT);
    }
}

static void choose(int i) {
    popup_close();                              /* before the picture is saved */
    if (i == TERMINAL && termwin()) wm_activate(termwin()->id);
    if (i == FILES) aode_launch("/files.aob");
    if (i == COLOR) aode_launch("/settings.aob");
    if (i == PICTURE) screenshot(screen_w, screen_h);
    if (i == CLOCK) rest_start(screen_w, screen_h);
}

int popup_mouse(const mouse_event_t* e) {
    if (pressed_here) {
        if (e->type == RELEASED && !e->buttons) pressed_here = 0;
        return 1;
    }
    if (!is_open) return 0;
    int inside = e->x >= left && e->x < left + MENU_W && e->y >= top && e->y < top + MENU_H;
    int i = !inside || e->y < top + EDGE || e->y >= top + EDGE + COUNT * ITEM_H ? -1 : (e->y - top - EDGE) / ITEM_H;
    if (e->type == MOVED && i != hot) { hot = i; damage(); }
    if (e->type == PRESSED && !inside) { popup_close(); return 0; }     /* and the click does its work there */
    if (e->type == PRESSED && e->button == 1 && i >= 0) { choose(i); pressed_here = 1; }
    return inside;
}

int popup_key(uint8_t key) {
    if (!is_open) return 0;
    if (key == KEY_DOWN) hot = (hot + 1) % COUNT;
    else if (key == KEY_UP) hot = hot <= 0 ? COUNT - 1 : hot - 1;
    else if ((key == '\n' || key == '\r') && hot >= 0) { choose(hot); return 1; }
    else popup_close();
    damage();
    return 1;
}
