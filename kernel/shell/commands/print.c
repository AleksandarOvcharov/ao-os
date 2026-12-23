/* Number printing shared by the commands. */
#include "commands_internal.h"

/* Says so and returns 1 if name is a file or folder that AO OS needs. */
int is_system_file(const char* name) {
    if (!fs_is_system(name)) return 0;
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring("Error: This belongs to the system: ");
    terminal_writestring(name);
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    return 1;
}

void print_uint32(uint32_t n) {
    char tmp[12];
    int t = 0;
    if (n == 0) { terminal_putchar('0'); return; }
    while (n > 0) { tmp[t++] = '0' + (n % 10); n /= 10; }
    while (t > 0) terminal_putchar(tmp[--t]);
}

void print_size(size_t bytes) {
    if (bytes >= 1024 * 1024) {
        print_uint32((uint32_t)(bytes / (1024 * 1024)));
        terminal_writestring(" MB");
    } else if (bytes >= 1024) {
        print_uint32((uint32_t)(bytes / 1024));
        terminal_writestring(" KB");
    } else {
        print_uint32((uint32_t)bytes);
        terminal_writestring(" B");
    }
}
