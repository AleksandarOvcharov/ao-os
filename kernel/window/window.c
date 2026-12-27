/* Opening, resizing and removing windows, their surfaces, and what changed in them */
#include "window.h"
#include "process.h"
#include "entropy.h"
#include "pmm.h"
#include "string.h"

static window_t windows[DESK_WINDOWS_MAX];
static int next_id, screen_w, screen_h, front;
static int shut;                                /* the desktop is ending: programs get no more windows */

void window_reset(int w, int h) {
    memset(windows, 0, sizeof windows);
    next_id = 1;
    shut = front = 0;
    screen_w = w;
    screen_h = h;
}

void window_shut(void) { shut = 1; }

window_t* window_of(uint64_t pid) {
    for (int i = 0; i < DESK_WINDOWS_MAX; i++) if (windows[i].used && windows[i].pid == pid && !windows[i].dead) return &windows[i];
    return 0;
}

window_t* window_by_id(int id) {
    for (int i = 0; i < DESK_WINDOWS_MAX; i++) if (windows[i].used && windows[i].id == id) return &windows[i];
    return 0;
}

window_t* window_next(int id) {
    window_t* next = 0;
    for (int i = 0; i < DESK_WINDOWS_MAX; i++)
        if (windows[i].used && windows[i].id > id && (!next || windows[i].id < next->id)) next = &windows[i];
    return next;
}

window_t* window_front(void) { return window_by_id(front); }
void window_to_front(int id) { front = id; }

void window_changed(window_t* win, int x, int y, int w, int h) {
    int x1 = x + w > win->w ? win->w : x + w, y1 = y + h > win->h ? win->h : y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= x1 || y >= y1) return;
    uint64_t flags = arch_irq_save();
    int first = win->x0 >= win->x1;
    if (first || x < win->x0) win->x0 = x;
    if (first || y < win->y0) win->y0 = y;
    if (first || x1 > win->x1) win->x1 = x1;
    if (first || y1 > win->y1) win->y1 = y1;
    arch_irq_restore(flags);
}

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

static window_t* add(const char* title, int w, int h, uint64_t pid) {
    uint64_t flags = arch_irq_save();
    window_t* win = 0;
    for (int i = 0; i < DESK_WINDOWS_MAX && !win && !shut && !window_of(pid); i++) if (!windows[i].used) win = &windows[i];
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
    }
    arch_irq_restore(flags);
    return win;
}

window_t* window_open(const char* title, int w, int h, uint64_t pid, int resizable) {
    if (w < 1 || h < 1) return 0;
    w = limit(w, 96, screen_w);
    h = limit(h, 32, screen_h);
    uint32_t* pixels = surface(w, h, 0);
    if (!pixels) return 0;
    uint64_t flags = arch_irq_save();           /* nobody sees it without its pixels */
    window_t* win = add(title, w, h, pid);
    if (win) { win->pixels = pixels; win->resizable = resizable; }
    arch_irq_restore(flags);
    if (!win) free_surface(pixels, w, h);
    return win;
}

window_t* window_open_terminal(const char* title, terminal_t* t, uint64_t pid) {
    uint64_t flags = arch_irq_save();
    window_t* win = add(title, t->cols, t->rows, pid);
    if (win) { win->term = t; strcpy(win->icon, "terminal"); }
    arch_irq_restore(flags);
    return win;
}

void window_remove(window_t* win) {
    uint32_t* pixels = win->pixels;
    win->used = 0;
    free_surface(pixels, win->w, win->h);
}

int window_resize(window_t* win, int w, int h) {
    if (!win->pixels) return -1;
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
    win->pixels = now;
    win->w = w;
    win->h = h;
    win->x0 = win->x1 = 0;                      /* the desktop draws all of it */
    win->resizing = 0;
    arch_irq_restore(flags);
    free_surface(old, old_w, old_h);
    return 0;
}
