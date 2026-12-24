/* The window list: opening, stacking, sizes and what waits for each window */
#include "wm.h"
#include "entropy.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"
#include "string.h"

static window_t windows[MAX_WINDOWS];
static window_t* stack[MAX_WINDOWS];            /* back to front */
static int count, next_id, screen_w, screen_h;
static int shut;                                /* the desktop is ending: programs get no more windows */

void window_reset(int w, int h) {
    memset(windows, 0, sizeof windows);
    count = 0;
    next_id = 1;
    shut = 0;
    screen_w = w;
    screen_h = h;
}

void window_shut(void) { shut = 1; }

static uint64_t pages_for(int w, int h) { return ((uint64_t)w * h * 4 + PAGE_SIZE - 1) / PAGE_SIZE; }

/* A w*h surface filled with rgb, or 0. */
static uint32_t* surface(int w, int h, uint32_t rgb) {
    uint32_t* p = (uint32_t*)(uintptr_t)pmm_alloc_pages(pages_for(w, h));
    for (int i = 0; p && i < w * h; i++) p[i] = rgb;
    return p;
}

static void free_surface(uint32_t* p, int w, int h) {
    if (p) pmm_free_pages((uint64_t)(uintptr_t)p, pages_for(w, h));
}

static int limit(int v, int low, int high) { return v > high ? high : (v < low ? low : v); }

window_t* window_open(const char* title, int w, int h, uint64_t pid, int resizable) {
    if (w < 1 || h < 1) return 0;
    w = limit(w, 96, screen_w);
    h = limit(h, 32, screen_h);
    uint32_t* pixels = surface(w, h, 0);
    if (!pixels) return 0;

    uint64_t flags = arch_irq_save();
    window_t* win = 0;
    for (int i = 0; i < MAX_WINDOWS && !win && !shut && !window_of(pid); i++) if (!windows[i].used) win = &windows[i];
    if (win) {
        memset(win, 0, sizeof *win);
        win->used = 1;
        win->id = next_id++;
        strncpy(win->title, title, sizeof win->title - 1);
        win->pid = pid;
        win->w = w;
        win->h = h;
        win->pixels = pixels;
        win->resizable = resizable;
        int step = 28 * ((win->id - 1) % MAX_WINDOWS);
        win->x = limit(120 + step, 0, limit(screen_w - w - 2 * BORDER, 0, screen_w));
        win->y = limit(16 + step, 0, limit(screen_h - TASKBAR_HEIGHT - h - 2 * BORDER - TITLE_H, 0, screen_h));
        stack[count++] = win;
        window_damage(win);
        if (count > 1) window_damage(stack[count - 2]);      /* it lost the focus */
    }
    arch_irq_restore(flags);
    if (!win) free_surface(pixels, w, h);
    return win;
}

static void unstack(window_t* win) {
    int i = 0;
    while (i < count && stack[i] != win) i++;
    if (i == count) return;
    for (count--; i < count; i++) stack[i] = stack[i + 1];
}

void window_remove(window_t* win) {
    uint64_t flags = arch_irq_save();
    window_damage(win);
    unstack(win);
    uint32_t* pixels = win->pixels;
    win->used = 0;
    if (window_focused()) window_damage(window_focused());
    arch_irq_restore(flags);
    free_surface(pixels, win->w, win->h);
}

int window_resize(window_t* win, int w, int h) {
    w = limit(w, 96, screen_w);
    h = limit(h, 32, screen_h);
    if (w == win->w && h == win->h) return 0;
    uint32_t* now = surface(w, h, C_FACE);
    if (!now) return -1;

    uint32_t* old = win->pixels;
    int old_w = win->w, old_h = win->h;
    win->resizing = 1;
    for (int y = 0; y < h && y < old_h; y++)
        memcpy(now + y * w, old + y * old_w, (size_t)(w < old_w ? w : old_w) * 4);
    uint64_t flags = arch_irq_save();
    window_damage(win);
    win->pixels = now;
    win->w = w;
    win->h = h;
    win->resizing = 0;
    window_damage(win);
    arch_irq_restore(flags);
    free_surface(old, old_w, old_h);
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
    win->x = win->old_x;
    win->y = win->old_y;
    win->maximized = 0;
    window_damage(win);
}

window_t* window_of(uint64_t pid) {
    for (int i = 0; i < count; i++) if (stack[i]->pid == pid && !stack[i]->dead) return stack[i];
    return 0;
}

window_t* window_focused(void) {
    for (int i = count - 1; i >= 0; i--) if (!stack[i]->minimized) return stack[i];
    return 0;
}

window_t* window_next(void) { return count ? stack[0] : 0; }

window_t* window_at(int x, int y) {
    for (int i = count - 1; i >= 0; i--)
        if (!stack[i]->minimized && frame_hit(stack[i], x, y) != HIT_NONE) return stack[i];
    return 0;
}

int window_stack(window_t** out) {
    uint64_t flags = arch_irq_save();
    int n = count;
    for (int i = 0; i < n; i++) out[i] = stack[i];
    arch_irq_restore(flags);
    return n;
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

/* ── For the taskbar ────────────────────────────────────────────────────── */

int wm_list(wm_info_t* out, int max) {
    int n = 0, last = 0;
    uint64_t flags = arch_irq_save();
    window_t* front = window_focused();
    while (n < max) {
        window_t* win = 0;                          /* the oldest one newer than the last */
        for (int i = 0; i < count; i++)
            if (stack[i]->id > last && (!win || stack[i]->id < win->id)) win = stack[i];
        if (!win) break;
        last = out[n].id = win->id;
        memcpy(out[n].title, win->title, sizeof out[n].title);
        out[n].minimized = win->minimized;
        out[n].focused = win == front;
        n++;
    }
    arch_irq_restore(flags);
    return n;
}

static window_t* by_id(int id) {
    for (int i = 0; i < count; i++) if (stack[i]->id == id) return stack[i];
    return 0;
}

void wm_activate(int id) {
    uint64_t flags = arch_irq_save();
    window_t* win = by_id(id);
    if (win && (win->minimized || win != window_focused())) {
        if (window_focused()) window_damage(window_focused());
        win->minimized = 0;
        unstack(win);
        stack[count++] = win;
        window_damage(win);
    }
    arch_irq_restore(flags);
}

void wm_minimize(int id) {
    uint64_t flags = arch_irq_save();
    window_t* win = by_id(id);
    if (win && !win->minimized) {
        window_damage(win);
        win->minimized = 1;
        unstack(win);                               /* to the back, so the next one gets the focus */
        for (int i = count++; i > 0; i--) stack[i] = stack[i - 1];
        stack[0] = win;
        if (window_focused()) window_damage(window_focused());
    }
    arch_irq_restore(flags);
}

void window_show_desktop(void) {
    static int ids[MAX_WINDOWS], n;             /* what it minimized the last time, back to front */
    window_t* all[MAX_WINDOWS];
    int seen = 0, have = window_stack(all), now[MAX_WINDOWS];
    for (int i = 0; i < have; i++) if (!all[i]->minimized) now[seen++] = all[i]->id;
    if (!seen) {
        for (int i = 0; i < n; i++) wm_activate(ids[i]);
        n = 0;
        return;
    }
    for (n = 0; n < seen; n++) { ids[n] = now[n]; wm_minimize(now[n]); }
}

/* ── What waits for the program ─────────────────────────────────────────── */

void window_push_event(window_t* win, const mouse_event_t* e) {
    uint64_t flags = arch_irq_save();
    int last = (win->ev_head + WQUEUE - 1) % WQUEUE, next = (win->ev_head + 1) % WQUEUE;
    if (e->type == 1 && win->ev_head != win->ev_tail && win->events[last].type == 1) win->events[last] = *e;
    else if (next != win->ev_tail) { win->events[win->ev_head] = *e; win->ev_head = next; }
    arch_irq_restore(flags);
}

int window_pop_event(window_t* win, mouse_event_t* out) {
    if (win->ev_head == win->ev_tail) return 0;
    *out = win->events[win->ev_tail];
    win->ev_tail = (win->ev_tail + 1) % WQUEUE;
    if (out->type == 2) win->closing = 0;           /* a button: it still works for its user */
    return 1;
}

void window_push_key(window_t* win, uint8_t key) {
    uint64_t flags = arch_irq_save();
    int next = (win->key_head + 1) % WQUEUE;
    if (next != win->key_tail) { win->keys[win->key_head] = key; win->key_head = next; }
    arch_irq_restore(flags);
}

uint8_t window_pop_key(window_t* win) {
    if (win->key_head == win->key_tail) return 0;
    uint8_t key = win->keys[win->key_tail];
    win->key_tail = (win->key_tail + 1) % WQUEUE;
    win->closing = 0;
    return key;
}

/* The terminal is only put away: the shell lives in it. A program is asked to
 * end, and made to end the second time, unless it took a key or a click since
 * then: it may have asked about unsaved text and been told to stay. */
void window_ask_close(window_t* win) {
    if (!win->pid) { wm_minimize(win->id); return; }
    signal_post(process_get(win->pid), win->closing ? SIGKILL : SIGTERM);
    win->closing = 1;
}
