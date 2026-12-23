/* reboot and shutdown. */
#include "commands_internal.h"

/* 1 if nothing unsaved is left in a window: the desktop has ended, or was not there. */
static int desktop_left(void (*then)(void)) {
    if (!aode_active()) return 1;
    if (process_get_current()->pid) { aode_quit_then(then); return 0; }     /* this terminal closes too */
    if (aode_quit_wait()) return 1;
    terminal_writestring("A program is still open.\n");
    return 0;
}

void cmd_reboot(void) {
    if (!desktop_left(system_reboot)) return;
    uint8_t warning_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    terminal_setcolor(warning_color);
    terminal_writestring("\nRebooting system...\n");
    system_reboot();
}

void cmd_shutdown(void) {
    if (!desktop_left(system_shutdown)) return;
    uint8_t warning_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    terminal_setcolor(warning_color);
    system_shutdown();
}
