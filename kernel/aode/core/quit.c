/* Leaving the desktop: first its programs end, or one of them keeps it open */
#include "../wm/wm.h"
#include "fs.h"
#include "ksignal.h"
#include "process.h"
#include "shell.h"
#include "timer.h"

static volatile int quitting;
static void (*last)(void);

void quit_reset(void) { quitting = 0; last = 0; }

void aode_quit(void) { quitting = 1; }

void aode_quit_then(void (*then)(void)) {
    if (!shell_at_prompt(&terminal_first()->shell)) {                   /* an editor there may hold unsaved text */
        termwin_show();
        taskbar_say("The terminal is busy");
        return;
    }
    last = then;
    aode_quit();
}

void quit_last(void) {
    if (!last) return;
    fs_lock();                                  /* no program is writing to the disk now */
    last();
}

int aode_quit_wait(void) {
    aode_quit();
    while (aode_active() && quitting) process_idle();
    return !aode_active();
}

/* Removes the windows of programs that ended. Returns how many programs still have one. */
int quit_sweep(void) {
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack), left = 0;
    for (int i = 0; i < n; i++) {
        if (stack[i]->dead) {
            if (stack[i]->term) termwin_gone(stack[i]);
            window_remove(stack[i]);
        }
        else if (stack[i]->pid) left++;
    }
    return left;
}

/* When the desktop was asked to quit: asks every program with a window to end, as its close button
 * does. 1 when none is left. If one stays for a second, it may be asking about unsaved text: the
 * desktop stays too, with it in front. */
int quit_ready(void) {
    static uint32_t asked_at;                   /* 0: not yet */
    if (!quitting) return 0;
    uint32_t now = timer_get_ticks();
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    if (!quit_sweep()) { asked_at = 0; return 1; }
    if (!asked_at) {
        asked_at = now ? now : 1;
        for (int i = 0; i < n; i++) if (stack[i]->pid) window_ask_close(stack[i]);
    } else if (now - asked_at > TIMER_HZ) {
        asked_at = 0;
        quit_reset();
        taskbar_say("A program is still open");
        window_t* win = 0;
        n = window_stack(stack);
        for (int i = 0; i < n; i++) if (stack[i]->pid) win = stack[i];
        if (win) wm_activate(win->id);
    }
    return 0;
}

/* No more windows. Ends a program that opened one at the last moment. */
void quit_programs(void) {
    window_shut();
    for (int sig = SIGTERM, round = 0; round < 2; sig = SIGKILL, round++) {
        window_t* stack[MAX_WINDOWS];
        int n = window_stack(stack);
        for (int i = 0; i < n; i++) if (stack[i]->pid) signal_post(process_get(stack[i]->pid), sig);
        for (int t = 0; t < 100 && quit_sweep(); t++) process_sleep_ticks(1);
    }
}
