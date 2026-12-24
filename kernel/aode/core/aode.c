/* AODE: starting the desktop, its main loop and its end */
#include "../wm/wm.h"
#include "entropy.h"
#include "fs.h"
#include "gfx.h"
#include "keyboard.h"
#include "process.h"
#include "string.h"
#include "vga.h"

static volatile int active;

int aode_active(void) { return active; }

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

    while (!quit_ready()) {
        input_run();
        quit_sweep();
        process_reap_terminated();
        taskbar_tick();
        rest_tick();
        compose_run();
        process_sleep_ticks(1);
    }

    quit_programs();
    termwin_close();
    keyboard_redirect(0);
    active = 0;
    terminal_repaint();
    quit_last();
    process_exit(0);
}

int aode_start(void) {
    int w = gfx_width(), h = gfx_height();
    if (active || w == 0 || w > 1920) return -1;
    window_reset(w, h);
    compose_reset(w, h);
    if (termwin_open() != 0) return -1;
    quit_reset();
    active = 1;
    keyboard_redirect(1);

    uint64_t flags = arch_irq_save();           /* it is ready to run at once */
    process_t* p = process_create("aode", (uint64_t)(uintptr_t)desktop_main, 0);
    if (p) {
        p->urgent = 1;
        strcpy(p->cwd, FS_HOME);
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
    if (process_get_current()) process_get_current()->term = 0;
    if (!active) return;
    active = 0;
    terminal_to_window(0, 0, 0, 0);
    terminal_repaint();
}
