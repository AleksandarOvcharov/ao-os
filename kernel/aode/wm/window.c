/* Opening, resizing and removing windows, and their surfaces */
#include "wm.h"
#include "process.h"
#include "entropy.h"
#include "pmm.h"
#include "string.h"

#define KEEP (3 * BUTTON_W + 44)        /* this much of a title stays on the screen: the buttons and 40 pixels to drag */

static window_t windows[MAX_WINDOWS];
static int next_id, screen_w, screen_h;
static int shut;                                /* the desktop is ending: programs get no more windows */

void window_reset(int w, int h) {
    memset(windows, 0, sizeof windows);
    stack_reset();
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
        uint64_t table = process_table_lock();
        process_t* program = process_get(pid);
        if (program) strncpy(win->icon, program->name, sizeof win->icon - 1);
        process_table_unlock(table);
        win->w = w;
        win->h = h;
        win->pixels = pixels;
        win->resizable = resizable;
        int step = 28 * ((win->id - 1) % 8);
        win->x = limit(120 + step, 0, limit(screen_w - w - 2 * BORDER, 0, screen_w));
        win->y = limit(16 + step, 0, limit(screen_h - TASKBAR_HEIGHT - h - 2 * BORDER - TITLE_H, 0, screen_h));
        stack_add(win);
    }
    arch_irq_restore(flags);
    if (!win) free_surface(pixels, w, h);
    return win;
}

void window_remove(window_t* win) {
    uint64_t flags = arch_irq_save();
    window_damage(win);
    stack_remove(win);
    uint32_t* pixels = win->pixels;
    win->used = 0;
    if (window_focused()) window_damage(window_focused());
    arch_irq_restore(flags);
    free_surface(pixels, win->w, win->h);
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
