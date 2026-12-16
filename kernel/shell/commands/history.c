/* history: list the commands typed so far. */
#include "commands_internal.h"

void cmd_history(void) {
    if (history_count == 0) {
        terminal_writestring("No history.\n");
        return;
    }

    uint8_t idx_color = vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    uint8_t cmd_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    for (int i = history_count - 1; i >= 0; i--) {
        terminal_setcolor(idx_color);
        print_uint32((uint32_t)(history_count - i));
        terminal_writestring("  ");
        terminal_setcolor(cmd_color);
        terminal_writestring(history[i]);
        terminal_writestring("\n");
    }
}
