/* reboot and shutdown. */
#include "commands_internal.h"

void cmd_reboot(void) {
    uint8_t warning_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    terminal_setcolor(warning_color);
    terminal_writestring("\nRebooting system...\n");
    system_reboot();
}

void cmd_shutdown(void) {
    uint8_t warning_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    terminal_setcolor(warning_color);
    system_shutdown();
}
