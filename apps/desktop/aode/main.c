/* AODE, the desktop of AO OS: the start and the main loop.
 *
 * It is a program like any other, but the kernel starts it (the command aode, kernel/window/desktop.c), and only then
 * SYS_DESKTOP answers it. It takes all keys and the mouse, and draws the whole screen: the windows, whose pixels and
 * text the kernel has, and all that is around them. If it crashes, the kernel starts it again. */
#include "ao.h"
#include "wm/wm.h"

void _start(void) {
    ao_screen_t s;
    if (ao_argc() > 1 && ao_strcmp(ao_argv(1), "menu") == 0) bootmenu();
    if (sys_state(1) != 0) {
        ao_print("The desktop starts with the command aode.\n");
        ao_exit(1);
    }
    if (ao_screen(&s) != 0) ao_exit(DESK_LEFT);
    desktop_init(s.width, s.height);
    taskbar_init(s.width, s.height);
    input_reset(s.width, s.height);
    window_reset(s.width, s.height);
    compose_reset(s.width, s.height);
    aode_damage(0, 0, s.width, s.height);
    window_sync();

    while (!quit_ready()) {
        input_run();
        window_sync();
        window_tell();
        while (ao_waitpid(-1, 0, 1) > 0) {}
        sys_state(0);
        taskbar_tick();
        rest_tick();
        compose_run();
        ao_sleep_ticks(1);
    }
    ao_exit(quit_how());
}
