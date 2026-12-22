/* What is around a window: border, title bar and buttons */
#include "wm.h"

static int outer_w(const window_t* w) { return w->w + 2 * BORDER; }
static int outer_h(const window_t* w) { return w->h + 2 * BORDER + TITLE_H; }
static int close_x(const window_t* w) { return w->x + outer_w(w) - BORDER - BUTTON_W - 2; }

void frame_draw(canvas_t* c, const window_t* win, int focused) {
    if (win->x >= c->x + c->w || win->y >= c->y + c->h || win->x + outer_w(win) <= c->x || win->y + outer_h(win) <= c->y) return;

    int ix = win->x + BORDER, iy = win->y + BORDER;
    canvas_box(c, win->x, win->y, outer_w(win), outer_h(win), 0);
    canvas_fill(c, ix, iy, win->w, TITLE_H - 1, focused ? C_TITLE : C_SHADOW);

    char title[33];
    int room = (win->w - 2 * BUTTON_W - 12) / 8, n = 0;
    while (win->title[n] && n < room && n < 32) { title[n] = win->title[n]; n++; }
    title[n] = '\0';
    canvas_text(c, ix + 4, iy + 1, title, C_TITLE_TEXT, NO_COLOR);

    int x = close_x(win);
    canvas_box(c, x, iy + 2, BUTTON_W, TITLE_H - 5, 0);
    canvas_text(c, x + 5, iy + 1, "x", C_TEXT, NO_COLOR);
    canvas_box(c, x - BUTTON_W, iy + 2, BUTTON_W, TITLE_H - 5, 0);
    canvas_fill(c, x - BUTTON_W + 5, iy + 12, 8, 2, C_TEXT);

    canvas_blit(c, ix, iy + TITLE_H, win->w, win->h, win->pixels);
}

int frame_hit(const window_t* win, int x, int y) {
    x -= win->x;
    y -= win->y;
    if (x < 0 || y < 0 || x >= outer_w(win) || y >= outer_h(win)) return HIT_NONE;
    int right = outer_w(win) - x, bottom = outer_h(win) - y;
    /* the corner of the border itself, so that no pixel of the inside is lost */
    if (win->resizable && ((right <= BORDER && bottom <= GRIP) || (bottom <= BORDER && right <= GRIP))) return HIT_RESIZE;
    if (y < BORDER + TITLE_H) {
        int b = close_x(win) - win->x;
        if (y >= BORDER && x >= b && x < b + BUTTON_W) return HIT_CLOSE;
        if (y >= BORDER && x >= b - BUTTON_W && x < b) return HIT_MINIMIZE;
        return HIT_TITLE;
    }
    if (x < BORDER || right <= BORDER || bottom <= BORDER) return HIT_TITLE;
    return HIT_INSIDE;
}
