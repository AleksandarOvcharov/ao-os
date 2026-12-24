/* Puts the picture together: what changed is drawn in strips and copied to the screen */
#include "../wm/wm.h"
#include "entropy.h"
#include "gfx.h"

#define MAX_RECTS 16
#define STRIP_H   16
#define MAX_W     1920

typedef struct { int x0, y0, x1, y1; } rect_t;

static rect_t rects[MAX_RECTS];                 /* any process and any interrupt adds to these */
static int nrects, screen_w, screen_h;
static uint32_t strip[STRIP_H * MAX_W];

void compose_reset(int w, int h) {
    nrects = 0;
    screen_w = w;
    screen_h = h;
}

static void grow(rect_t* r, const rect_t* by) {
    if (by->x0 < r->x0) r->x0 = by->x0;
    if (by->y0 < r->y0) r->y0 = by->y0;
    if (by->x1 > r->x1) r->x1 = by->x1;
    if (by->y1 > r->y1) r->y1 = by->y1;
}

void aode_damage(int x, int y, int w, int h) {
    rect_t n = { x < 0 ? 0 : x, y < 0 ? 0 : y, x + w > screen_w ? screen_w : x + w, y + h > screen_h ? screen_h : y + h };
    if (n.x0 >= n.x1 || n.y0 >= n.y1) return;
    uint64_t flags = arch_irq_save();
    int i = 0;                                  /* join one it touches; if all are taken, the last */
    while (i < nrects && (n.x0 > rects[i].x1 || n.x1 < rects[i].x0 || n.y0 > rects[i].y1 || n.y1 < rects[i].y0)) i++;
    if (i == nrects && nrects < MAX_RECTS) rects[nrects++] = n;
    else grow(&rects[i < nrects ? i : nrects - 1], &n);
    arch_irq_restore(flags);
}

static int covers(const window_t* w, const canvas_t* c) {
    return !w->minimized && w->x <= c->x && w->y <= c->y && w->x + w->w + 2 * BORDER >= c->x + c->w
        && w->y + w->h + 2 * BORDER + TITLE_H >= c->y + c->h;
}

void compose_strip(canvas_t* c) {
    if (rest_is_on()) { rest_draw(c); return; }
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    window_t* front = window_focused();
    int first = n - 1;                          /* nothing behind a window that covers it all is drawn */
    while (first >= 0 && !covers(stack[first], c)) first--;
    if (first < 0) { desktop_draw(c); first = 0; }
    for (int i = first; i < n; i++) if (!stack[i]->minimized) frame_draw(c, stack[i], stack[i] == front);
    taskbar_draw(c);
    popup_draw(c);
}

static void draw(const rect_t* r) {
    for (int y = r->y0; y < r->y1; y += STRIP_H) {
        canvas_t c = { strip, r->x0, y, r->x1 - r->x0, r->y1 - y < STRIP_H ? r->y1 - y : STRIP_H };
        compose_strip(&c);
        gfx_blit(c.x, c.y, c.w, c.h, strip);
    }
}

void compose_run(void) {
    rect_t todo[MAX_RECTS];
    uint64_t flags = arch_irq_save();
    int n = nrects;
    for (int i = 0; i < n; i++) todo[i] = rects[i];
    nrects = 0;
    arch_irq_restore(flags);
    for (int i = 0; i < n; i++) draw(&todo[i]);
}
