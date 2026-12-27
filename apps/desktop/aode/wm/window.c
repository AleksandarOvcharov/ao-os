/* The windows on the screen: where they are and how big. What is in them, and which there are, the kernel knows. */
#include "wm.h"
#include "string.h"

#define KEEP (3 * BUTTON_W + 44)        /* this much of a title stays on the screen: the buttons and 40 pixels to drag */

static window_t windows[MAX_WINDOWS];
static int screen_w, screen_h;

void window_reset(int w, int h) {
    memset(windows, 0, sizeof windows);
    stack_reset();
    screen_w = w;
    screen_h = h;
}

static int limit(int v, int low, int high) { return v > high ? high : (v < low ? low : v); }

static void add(const desk_window_t* from) {
    window_t* win = windows;
    while (win < windows + MAX_WINDOWS && win->used) win++;
    if (win == windows + MAX_WINDOWS) return;
    memset(win, 0, sizeof *win);
    win->used = 1;
    win->id = from->id;
    win->program = from->program;
    win->resizable = from->resizable;
    win->took = from->took;
    strcpy(win->title, from->title);
    strcpy(win->icon, from->icon);
    win->terminal = from->terminal;
    win->w = from->w;
    win->h = from->h;
    if (win->terminal) {
        win->cols = from->w;
        win->rows = from->h;
        win->w = limit(terminal_w(from->w), 96, screen_w);
        win->h = limit(terminal_h(from->h), 32, screen_h);
    }
    int step = 28 * ((win->id - 1) % 8);
    win->x = limit(120 + step, 0, limit(screen_w - win->w - 2 * BORDER, 0, screen_w));
    win->y = limit(16 + step, 0, limit(screen_h - TASKBAR_HEIGHT - win->h - 2 * BORDER - TITLE_H, 0, screen_h));
    stack_add(win);
}

static void update(window_t* win, const desk_window_t* from) {
    if (strcmp(win->title, from->title) != 0) {
        strcpy(win->title, from->title);
        window_damage(win);                     /* the taskbar looks for itself */
    }
    win->terminal = from->terminal;
    if (win->took != from->took) win->closing = 0;
    win->took = from->took;
    if (from->x0 >= from->x1) return;
    if (win->terminal) terminal_damage(win, from->x0, from->y0, from->x1, from->y1);
    else window_damage_inside(win, from->x0, from->y0, from->x1 - from->x0, from->y1 - from->y0);
}

static void drop(window_t* win) {
    window_damage(win);
    stack_remove(win);
    win->used = 0;
    if (window_focused()) window_damage(window_focused());
}

void window_sync(void) {
    static desk_window_t now[MAX_WINDOWS];
    int n = sys_windows(now, MAX_WINDOWS);
    if (n < 0) return;
    for (int i = 0; i < MAX_WINDOWS; i++) {
        int k = 0;
        while (k < n && now[k].id != windows[i].id) k++;
        if (windows[i].used && k == n) drop(&windows[i]);
    }
    for (int k = 0; k < n; k++) {
        window_t* win = window_by_id(now[k].id);
        if (win) update(win, &now[k]);
        else add(&now[k]);
    }
}

void window_tell(void) {
    window_t* front = window_focused();
    for (int i = 0; i < MAX_WINDOWS; i++) {
        window_t* win = &windows[i];
        int x = win->x + BORDER, y = win->y + BORDER + TITLE_H, first = 1 + (win == front);
        if (!win->used || (win->told == first && win->told_x == x && win->told_y == y)) continue;
        sys_place(win->id, x, y, win == front);
        win->told = first;
        win->told_x = x;
        win->told_y = y;
    }
}

void window_move(window_t* win, int x, int y) {
    int outer = win->w + 2 * BORDER;
    window_damage(win);
    win->x = limit(x, KEEP - outer, screen_w - KEEP);
    win->y = limit(y, 0, screen_h - TASKBAR_HEIGHT - BORDER - TITLE_H);
    window_damage(win);
}

int window_resize(window_t* win, int w, int h) {
    w = limit(w, 96, screen_w);
    h = limit(h, 32, screen_h);
    if (w == win->w && h == win->h) return 0;
    if (sys_resize(win->id, w, h) != 0) return -1;
    window_damage(win);
    win->w = w;
    win->h = h;
    window_move(win, win->x, win->y);           /* a narrower one may have ended off the screen */
    return 0;
}

void window_place(window_t* win, int where) {
    if (!win->resizable) return;
    int x = win->x, y = win->y, w = win->w, h = win->h, outer = where == PLACE_ALL ? screen_w : screen_w / 2;
    window_damage(win);
    if (window_resize(win, outer - 2 * BORDER, screen_h - TASKBAR_HEIGHT - 2 * BORDER - TITLE_H) != 0) return;
    win->x = where == PLACE_RIGHT ? screen_w - outer : 0;
    win->y = 0;
    if (!win->maximized) {
        win->old_x = x;
        win->old_y = y;
        win->old_w = w;
        win->old_h = h;
    }
    win->maximized = 1;
    window_damage(win);
}

void window_maximize(window_t* win) {
    if (!win->maximized) { window_place(win, PLACE_ALL); return; }
    window_damage(win);
    if (window_resize(win, win->old_w, win->old_h) != 0) return;
    win->maximized = 0;
    window_move(win, win->old_x, win->old_y);
}

/* The first terminal is only put away: the machine's shell lives in it. A program is asked to
 * end, and made to end the second time, unless it took a key or a click since
 * then: it may have asked about unsaved text and been told to stay. */
void window_ask_close(window_t* win) {
    if (!win->program) { wm_minimize(win->id); return; }
    if (sys_close(win->id, win->closing) == 1) taskbar_say("It closes when its command ends");
    win->closing = 1;
}

void window_damage(const window_t* win) {
    aode_damage(win->x, win->y, win->w + 2 * BORDER, win->h + 2 * BORDER + TITLE_H);
}

void window_damage_inside(const window_t* win, int x, int y, int w, int h) {
    if (win->minimized) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > win->w) w = win->w - x;
    if (y + h > win->h) h = win->h - y;
    aode_damage(win->x + BORDER + x, win->y + BORDER + TITLE_H + y, w, h);
}
