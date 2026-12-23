/* What is around a window: border, title bar and buttons */
#include "wm.h"

static int outer_w(const window_t* w) { return w->w + 2 * BORDER; }
static int outer_h(const window_t* w) { return w->h + 2 * BORDER + TITLE_H; }
static int close_x(const window_t* w) { return w->x + outer_w(w) - BORDER - BUTTON_W - 2; }

void frame_draw(canvas_t* c, const window_t* win, int focused) {
    if (win->x >= c->x + c->w || win->y >= c->y + c->h || win->x + outer_w(win) <= c->x || win->y + outer_h(win) <= c->y) return;

    uint32_t text = focused ? 0xE6E9F0 : 0x8A90A2;
    int y = win->y + BORDER, x = close_x(win) + (BUTTON_W - 10) / 2, n = 0;
    canvas_fill(c, win->x, win->y, outer_w(win), outer_h(win), focused ? C_FRAME : C_FRAME_BACK);

    char title[sizeof win->title];                              /* in the middle, cut before the buttons */
    int room = (win->w - 4 * BUTTON_W - 16) / 8;
    for (; win->title[n] && n < room; n++) title[n] = win->title[n];
    title[n] = '\0';
    canvas_text(c, win->x + (outer_w(win) - n * 8) / 2, y, title, text, NO_COLOR);

    for (int i = 0; i < 9; i++) {                               /* a cross, two pixels thick */
        canvas_fill(c, x + i, y + 4 + i, 2, 1, text);
        canvas_fill(c, x + 8 - i, y + 4 + i, 2, 1, text);
    }
    canvas_fill(c, x - BUTTON_W, y + 11, 10, 2, text);
    canvas_blit(c, win->x + BORDER, y + TITLE_H, win->w, win->h, win->pixels);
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
