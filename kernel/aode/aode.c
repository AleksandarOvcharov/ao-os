/* AODE: starting and stopping the desktop, and its main loop */
#include "wm.h"
#include "aob.h"
#include "entropy.h"
#include "fs.h"
#include "gfx.h"
#include "keyboard.h"
#include "ksignal.h"
#include "process.h"
#include "string.h"
#include "system.h"
#include "timer.h"
#include "vga.h"

static volatile int active, quitting;
static volatile enum { TO_SHELL, RESTART, TURN_OFF } then;      /* what comes after the desktop */

int aode_active(void) { return active; }

void aode_quit(void) { then = TO_SHELL; quitting = 1; }
void aode_power(int off) { then = off ? TURN_OFF : RESTART; quitting = 1; }

int aode_quit_wait(void) {
    aode_quit();
    while (active && quitting) process_idle();
    return !active;
}

int aode_launch(const char* cmdline) {
    char name[FS_MAX_FILENAME];
    size_t n = 0;
    while (cmdline[n] && cmdline[n] != ' ' && n < sizeof name - 1) { name[n] = cmdline[n]; n++; }
    name[n] = '\0';
    aob_header_t h;
    if (fs_read_at(name, 0, (char*)&h, sizeof h) != (int)sizeof h || h.magic != AOB_MAGIC) return -1;
    if (!(h.flags & AOB_FLAG_WINDOW)) return termwin_run(cmdline);
    int pid = aob_start(name, cmdline, -1, -1);
    if (pid < 0) return -1;
    process_detach((uint64_t)pid);
    return 0;
}

/* Removes the windows of programs that ended. Returns how many programs still have one. */
static int sweep(void) {
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack), left = 0;
    for (int i = 0; i < n; i++) {
        if (stack[i]->dead) window_remove(stack[i]);
        else if (stack[i]->pid) left++;
    }
    return left;
}

/* Asks every program with a window to end, as its close button does. 1 when none is left. If one
 * stays for a second, it may be asking about unsaved text: the desktop stays too, with it in front. */
static int may_quit(void) {
    static uint32_t asked_at;                   /* 0: not yet */
    uint32_t now = timer_get_ticks();
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    if (!sweep()) { asked_at = 0; return 1; }
    if (!asked_at) {
        asked_at = now ? now : 1;
        for (int i = 0; i < n; i++) if (stack[i]->pid) window_ask_close(stack[i]);
    } else if (now - asked_at > TIMER_HZ) {
        asked_at = 0;
        quitting = 0;
        window_t* win = 0;
        n = window_stack(stack);
        for (int i = 0; i < n; i++) if (stack[i]->pid) win = stack[i];
        if (win) wm_activate(win->id);
    }
    return 0;
}

/* No more windows. Ends a program that opened one at the last moment. */
static void end_programs(void) {
    window_shut();
    for (int sig = SIGTERM, round = 0; round < 2; sig = SIGKILL, round++) {
        window_t* stack[MAX_WINDOWS];
        int n = window_stack(stack);
        for (int i = 0; i < n; i++) if (stack[i]->pid) signal_post(process_get(stack[i]->pid), sig);
        for (int t = 0; t < 100 && sweep(); t++) process_sleep_ticks(1);
    }
}

static void desktop_main(void) {
    int w = gfx_width(), h = gfx_height(), x, y, buttons;
    aode_config_load();
    desktop_init(w, h);
    taskbar_init(w, h);
    input_reset(w, h);
    mouse_flush();
    mouse_get(&x, &y, &buttons);
    gfx_cursor_move(x, y);
    aode_damage(0, 0, w, h);

    while (!quitting || !may_quit()) {
        input_run();
        sweep();
        process_reap_terminated();
        taskbar_tick();
        rest_tick();
        compose_run();
        process_sleep_ticks(1);
    }

    end_programs();
    termwin_close();
    keyboard_redirect(0);
    active = 0;
    terminal_repaint();
    if (then == RESTART) system_reboot();
    if (then == TURN_OFF) system_shutdown();
    process_exit(0);
}

int aode_start(void) {
    int w = gfx_width(), h = gfx_height();
    if (active || w == 0 || w > 1920) return -1;
    window_reset(w, h);
    compose_reset(w, h);
    if (termwin_open() != 0) return -1;
    quitting = 0;
    active = 1;
    keyboard_redirect(1);

    uint64_t flags = arch_irq_save();           /* it is ready to run at once */
    process_t* p = process_create("aode", (uint64_t)(uintptr_t)desktop_main, 0);
    if (p) {
        p->urgent = 1;
        strcpy(p->cwd, "/");
        process_detach(p->pid);
    }
    arch_irq_restore(flags);
    if (p) return 0;

    termwin_close();
    keyboard_redirect(0);
    active = 0;
    terminal_repaint();
    return -1;
}

int aode_dark(void) { return aode_config.dark; }

int aode_boot_wanted(void) {
    aode_config_load();
    return aode_config.boot;
}

int aode_set_boot(int on) {
    fs_lock();                                  /* the desktop loads the file every second */
    aode_config_load();
    aode_config.boot = on;
    int r = aode_config_save();
    fs_unlock();
    return r;
}

void aode_abandon(void) {
    if (!active) return;
    active = 0;
    terminal_to_window(0, 0, 0);
    terminal_repaint();
}
