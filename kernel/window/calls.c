/* SYS_DESKTOP: what the desktop asks (include/ao/desktop.h) */
#include "window.h"
#include "../syscall/syscall_internal.h"
#include "battery.h"
#include "entropy.h"
#include "fs.h"
#include "keyboard.h"
#include "ksignal.h"
#include "net.h"
#include "utf8.h"

_Static_assert(sizeof(desk_window_t) == 11 * 4 + WINDOW_TITLE + 32, "no hidden bytes go to a program");

static int lo(uint64_t v) { return (int)(int32_t)(uint32_t)v; }
static int hi(uint64_t v) { return (int)(int32_t)(uint32_t)(v >> 32); }

static int terminal_flags(const terminal_t* t) {
    return DESK_IS_TERMINAL | (t->foreground ? DESK_PROGRAM : 0) | (shell_at_prompt(&t->shell) ? DESK_PROMPT : 0)
        | (t->shell.running ? DESK_RUNNING : 0) | (keyboard_given(t) ? DESK_KEYS : 0);
}

static int tell_windows(uint64_t out, int max) {
    int n = 0;
    window_sweep();
    process_reap_terminated();
    for (window_t* win = window_next(0); win && n < max; win = window_next(win->id), n++) {
        desk_window_t it = { win->id, (int32_t)win->pid, win->w, win->h, win->resizable, win->term ? terminal_flags(win->term) : 0,
                             win->took, 0, 0, 0, 0, "", "" };
        uint64_t at = out + (uint64_t)n * sizeof it;
        if (!user_out_ok(at, sizeof it)) return -1;         /* before what changed is forgotten */
        uint64_t flags = arch_irq_save();
        it.x0 = win->x0; it.y0 = win->y0; it.x1 = win->x1; it.y1 = win->y1;
        win->x0 = win->x1 = 0;
        memcpy(it.title, win->title, sizeof it.title);
        memcpy(it.icon, win->icon, sizeof it.icon);
        arch_irq_restore(flags);
        if (copy_to_user(at, &it, sizeof it) != 0) return -1;
    }
    return n;
}

/* 0, or -1: it is gone, or this is not a part of it. */
static int give_pixels(uint64_t in) {
    desk_pixels_t p;
    if (copy_from_user(&p, in, sizeof p) != 0) return -1;
    if (p.x < 0 || p.y < 0 || p.w < 1 || p.h < 1 || p.w > 4096 || p.h > 4096 || p.stride < p.w || p.stride > 4096) return -1;
    if (!user_out_ok((uint64_t)(uintptr_t)p.to, ((uint64_t)(p.h - 1) * p.stride + p.w) * 4)) return -1;
    window_t* win = window_by_id(p.id);
    if (!win || !win->pixels || p.x > win->w - p.w || p.y > win->h - p.h) return -1;
    user_access_begin();
    for (int y = 0; y < p.h; y++) memcpy(p.to + y * p.stride, win->pixels + (p.y + y) * win->w + p.x, (size_t)p.w * 4);
    user_access_end();
    return 0;
}

static int give_cells(const window_t* win, uint64_t out) {
    const terminal_t* t = win->term;
    for (int row = 0; row < t->rows; row++) {
        uint64_t size = (uint64_t)t->cols * sizeof t->shown[0];
        if (copy_to_user(out + (uint64_t)row * size, t->shown + row * t->stride, size) != 0) return -1;
    }
    return 0;
}

static int tell_state(uint64_t out, int settings) {
    int busy = settings && !fs_try_lock();                  /* the disk is busy: the settings of the last time, then */
    if (settings && !busy) { aode_config_load(); fs_unlock(); }
    const net_config_t* net = net_get_config();
    int card = net_get_status()->driver != NET_DRIVER_NONE;
    desk_state_t s = {
        .quit = desktop_wanted_to_quit(), .bulgarian = keyboard_bulgarian(), .dark = aode_config.dark, .color = aode_config.color,
        .battery = battery_present(), .card = card, .online = card && net->configured && !net->guessed, .ip = net->ip, .busy = busy,
    };
    return copy_to_user(out, &s, sizeof s);
}

static int new_terminal(uint64_t title) {
    char s[WINDOW_TITLE];
    if (user_str_copy(s, title, sizeof s) < 0) return -1;
    const window_t* win = termwin_new(s);
    return win ? win->id : -1;
}

static int set_place(uint64_t in) {
    desk_place_t p;
    if (copy_from_user(&p, in, sizeof p) != 0) return -1;
    window_t* win = window_by_id(p.id);
    if (!win) return -1;
    win->x = p.x;
    win->y = p.y;
    if (p.front) window_to_front(p.id);
    else if (window_front() == win) window_to_front(0);
    return 0;
}

int sys_desktop(int what, uint64_t a, uint64_t b) {
    if (!aode_is_desktop()) return -1;
    switch (what) {
        case DESK_WINDOWS: return tell_windows(a, (int)b);
        case DESK_PIXELS: return give_pixels(a);
        case DESK_PLACE: return set_place(a);
        case DESK_TERMINAL: return new_terminal(a);
        case DESK_STATE: return tell_state(a, b != 0);
        case DESK_LANGUAGE: keyboard_set_bulgarian(a != 0); return 0;
        case DESK_STAY: desktop_stays(); return 0;
    }

    window_t* win = window_by_id((int)a);
    if (!win || win->dead) return -1;
    switch (what) {
        case DESK_KEY:
            if (win->term) termwin_key(win, (int)b);
            else window_push_key(win, (int)b);
            return 0;
        case DESK_MOUSE: {
            mouse_event_t e;
            if (copy_from_user(&e, b, sizeof e) != 0) return -1;
            window_push_event(win, &e);
            return 0;
        }
        case DESK_RESIZE: return window_resize(win, lo(b), hi(b));
        case DESK_CLOSE:
            if (!win->pid) return -1;
            if (win->term) return termwin_ask_close(win, b != 0);
            return signal_send(win->pid, b ? SIGKILL : SIGTERM);
    }

    if (!win->term) return -1;
    switch (what) {
        case DESK_CELLS: return give_cells(win, b);
        case DESK_SELECT: case DESK_SELECT_TO: terminal_select(win->term, lo(b), hi(b), what == DESK_SELECT); return 0;
        case DESK_SELECT_NONE: terminal_select_none(win->term); return 0;
        case DESK_COPY: return termwin_copy(win->term);
    }
    return -1;
}
