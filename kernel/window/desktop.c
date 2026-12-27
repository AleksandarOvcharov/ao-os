/* Starting the desktop, watching over it, and its end. The desktop is a program: if it crashes, it is started
 * again and finds the windows as they were, with everything that is not saved yet. */
#include "window.h"
#include "aob.h"
#include "fs.h"
#include "gfx.h"
#include "klog.h"
#include "keyboard.h"
#include "ksignal.h"
#include "process.h"
#include "string.h"
#include "system.h"
#include "timer.h"
#include "vga.h"

#define DESKTOP FS_BIN "aode.aob"

static volatile int active, quitting;           /* quitting: desk_state_t.quit */
static void (*last)(void);
static uint64_t watcher;                        /* the process that started the desktop, and waits for its end */

int aode_active(void) { return active; }

int aode_is_desktop(void) {
    const process_t* p = process_get_current();
    return active && p && p->is_user && p->parent_pid == watcher;
}

int desktop_wanted_to_quit(void) { return quitting; }
void desktop_stays(void) { quitting = 0; last = 0; }

int window_sweep(void) {
    int left = 0;
    for (window_t *win = window_next(0), *next; win; win = next) {
        next = window_next(win->id);
        if (win->dead) {
            if (win->term) termwin_gone(win);
            window_remove(win);
        } else if (win->pid) left++;
    }
    return left;
}

/* No more windows. Ends the programs that still have one: after an accident, or one that opened it at the last moment. */
static void end_programs(void) {
    window_shut();
    for (int sig = SIGTERM, round = 0; round < 2; sig = SIGKILL, round++) {
        for (window_t* win = window_next(0); win; win = window_next(win->id)) if (win->pid) signal_send(win->pid, sig);
        for (int t = 0; t < 100 && window_sweep(); t++) process_sleep_ticks(1);
    }
}

static void watch(void) {
    int how = -1;
    for (;;) {
        uint32_t began = timer_get_ticks();
        int pid = aob_start(DESKTOP, DESKTOP, 0);
        if (pid < 0) break;
        uint64_t flags = process_table_lock();
        process_t* p = process_get((uint64_t)pid);
        if (p) p->urgent = 1;
        process_table_unlock(flags);
        process_waitpid((uint64_t)pid, &how, 0);
        if ((how >= DESK_LEFT && how <= DESK_TURN_OFF) || timer_get_ticks() - began < 10 * TIMER_HZ) break;     /* else it would crash again and again */
    }

    int clean = how >= DESK_LEFT && how <= DESK_TURN_OFF;
    end_programs();
    terminal_select_none(terminal_first());
    window_t* first = terminal_first()->window;
    terminal_to_window(0, 0, 0, 0);
    window_remove(first);
    keyboard_redirect(0);
    active = 0;
    terminal_repaint();
    if (!clean) klog_error("The desktop ended by accident");
    if (how == DESK_RESTART) last = system_reboot;
    if (how == DESK_TURN_OFF) last = system_shutdown;
    if (clean && last) {
        fs_lock();                              /* no program is writing to the disk now */
        last();
    }
    process_exit(0);
}

int aode_start(void) {
    int w = gfx_width(), h = gfx_height();
    if (active || w == 0 || w > 1920 || fs_read_at(DESKTOP, 0, 0, 0) != 0) return -1;
    process_t* p = process_create("desktop", (uint64_t)(uintptr_t)watch, 0);
    if (!p) return -1;
    strcpy(p->cwd, p->home);
    watcher = p->pid;
    quitting = 0;
    last = 0;
    aode_config_load();
    window_reset(w, h);
    termwin_open();
    active = 1;
    keyboard_redirect(1);
    mouse_flush();
    int x, y, buttons;
    mouse_get(&x, &y, &buttons);
    gfx_cursor_move(x, y);
    process_detach(p->pid);
    process_activate(p->pid);
    return 0;
}

void aode_quit(void) { quitting = 1; }

void aode_quit_then(void (*then)(void)) {
    last = then;
    quitting = 2;
}

int aode_quit_wait(void) {
    aode_quit();
    while (aode_active() && quitting) process_idle();
    return !aode_active();
}

void aode_abandon(void) {
    if (process_get_current()) process_get_current()->term = 0;
    if (!active) return;
    active = 0;
    terminal_to_window(0, 0, 0, 0);
    terminal_repaint();
}
