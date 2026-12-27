/* Leaving the desktop: first its programs end, or one of them keeps it open */
#include "../wm/wm.h"

static int quitting, how;                       /* how: DESK_LEFT and so on */

void aode_quit(void) { quitting = 1; }
int  quit_how(void) { return how; }

/* 1 if the computer may go off: an editor in the first terminal may hold unsaved text. */
static int terminal_free(void) {
    window_t* first = window_of(0);
    if (!first || first->terminal & DESK_PROMPT) return 1;
    wm_activate(first->id);
    taskbar_say("The terminal is busy");
    return 0;
}

void aode_quit_then(int then) {
    if (!terminal_free()) return;
    how = then;
    aode_quit();
}

static void stay(void) {
    quitting = 0;
    how = DESK_LEFT;
    sys_stay();
}

/* When the desktop was asked to quit: asks every program with a window to end, as its close button
 * does. 1 when none is left. If one stays for a second, it may be asking about unsaved text: the
 * desktop stays too, with it in front. */
int quit_ready(void) {
    static uint32_t asked_at;                   /* 0: not yet */
    if (state.quit && !quitting) {              /* a command in a terminal */
        if (state.quit == 2 && !terminal_free()) stay();
        else quitting = 1;
    }
    if (!quitting) return 0;
    uint32_t now = sys_ticks();
    window_t* stack[MAX_WINDOWS];
    window_t* last = 0;
    int n = window_stack(stack);
    for (int i = 0; i < n; i++) if (stack[i]->program) last = stack[i];
    if (!last) return 1;
    if (!asked_at) {
        asked_at = now ? now : 1;
        for (int i = 0; i < n; i++) if (stack[i]->program) window_ask_close(stack[i]);
    } else if (now - asked_at > TIMER_HZ) {
        asked_at = 0;
        stay();
        taskbar_say("A program is still open");
        wm_activate(last->id);
    }
    return 0;
}
