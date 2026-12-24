/* The list of windows from back to front: which one has the focus, and what the taskbar asks of it */
#include "wm.h"
#include "entropy.h"
#include "string.h"

static window_t* stack[MAX_WINDOWS];            /* back to front */
static int count;

void stack_reset(void) { count = 0; }

void stack_add(window_t* win) {
    stack[count++] = win;
    window_damage(win);
    if (count > 1) window_damage(stack[count - 2]);      /* it lost the focus */
}

void stack_remove(window_t* win) {
    int i = 0;
    while (i < count && stack[i] != win) i++;
    if (i == count) return;
    for (count--; i < count; i++) stack[i] = stack[i + 1];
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
        strcpy(out[n].icon, win->term ? "terminal" : win->icon);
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
        stack_remove(win);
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
        stack_remove(win);                          /* to the back, so the next one gets the focus */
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
