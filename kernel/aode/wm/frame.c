/* What is around a window: border, title bar and buttons */
#include "wm.h"
#include "utf8.h"

static int outer_w(const window_t* w) { return w->w + 2 * BORDER; }
static int outer_h(const window_t* w) { return w->h + 2 * BORDER + TITLE_H; }
/* The buttons from right to left: close, maximize if the size can change, minimize. */
static int close_x(const window_t* w) { return w->x + outer_w(w) - BORDER - BUTTON_W - 2; }
static int minimize_x(const window_t* w) { return close_x(w) - (w->resizable ? 2 : 1) * BUTTON_W; }

void frame_draw(canvas_t* c, const window_t* win, int focused) {
    if (win->x >= c->x + c->w || win->y >= c->y + c->h || win->x + outer_w(win) <= c->x || win->y + outer_h(win) <= c->y) return;

    uint32_t text = focused ? 0xE6E9F0 : 0x8A90A2;
    int y = win->y + BORDER, x = close_x(win) + (BUTTON_W - 10) / 2;
    canvas_fill(c, win->x, win->y, outer_w(win), outer_h(win), focused ? C_FRAME : C_FRAME_BACK);

    char title[sizeof win->title];                              /* in the middle, cut before the buttons */
    int n = utf8_bytes(win->title, utf8_cut(win->title, sizeof title - 1), (win->w - 6 * BUTTON_W - 16) / 8);
    for (int i = 0; i < n; i++) title[i] = win->title[i];
    title[n] = '\0';
    canvas_text(c, win->x + (outer_w(win) - utf8_count(title, n) * 8) / 2, y, title, text, NO_COLOR);

    for (int i = 0; i < 9; i++) {                               /* a cross, two pixels thick */
        canvas_fill(c, x + i, y + 4 + i, 2, 1, text);
        canvas_fill(c, x + 8 - i, y + 4 + i, 2, 1, text);
    }
    if (win->resizable) {                                       /* a square; two of them: back to the old size */
        uint32_t face = focused ? C_FRAME : C_FRAME_BACK;
        int sx = x - BUTTON_W, back = win->maximized ? 2 : 0;
        if (back) canvas_fill(c, sx + 2, y + 4, 8, 7, text);
        canvas_fill(c, sx, y + 4 + back, 10 - back, 9 - back, text);
        canvas_fill(c, sx + 1, y + 6 + back, 8 - back, 6 - back, face);
    }
    canvas_fill(c, minimize_x(win) + (BUTTON_W - 10) / 2, y + 11, 10, 2, text);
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
        if (y >= BORDER && win->resizable && x >= b - BUTTON_W && x < b) return HIT_MAXIMIZE;
        b = minimize_x(win) - win->x;
        if (y >= BORDER && x >= b && x < b + BUTTON_W) return HIT_MINIMIZE;
        return HIT_TITLE;
    }
    if (x < BORDER || right <= BORDER || bottom <= BORDER) return HIT_TITLE;
    return HIT_INSIDE;
}
