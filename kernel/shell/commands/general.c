/* Small built-ins: clear, echo, about, color, sleep, divan. */
#include "commands_internal.h"

void cmd_clear(void) {
    terminal_clear();
}

void cmd_echo(const char* args) {
    if (args && *args) {
        terminal_writestring(args);
        terminal_writestring("\n");
    }
}

void cmd_about(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t highlight_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  AO OS - Aleksandar Ovcharov's OS\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("Version: ");
    terminal_setcolor(highlight_color);
    terminal_writestring(KERNEL_VERSION_STRING "\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("Architecture: ");
    terminal_setcolor(highlight_color);
#if defined(__x86_64__) || defined(__LP64__)
    terminal_writestring("x86_64 (64-bit)\n");
#else
    terminal_writestring("x86 (32-bit)\n");
#endif
    
    terminal_setcolor(normal_color);
    terminal_writestring("Author: ");
    terminal_setcolor(highlight_color);
    terminal_writestring("Aleksandar Ovcharov\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("License: ");
    terminal_setcolor(highlight_color);
    terminal_writestring("GNU GPL version 3, without any warranty\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("\n");
    terminal_writestring("A simple operating system written in\n");
    terminal_writestring("C and Assembly for educational purposes.\n");
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
}

static enum vga_color parse_color(const char* color_name) {
    if (strcmp(color_name, "black") == 0) return VGA_COLOR_BLACK;
    if (strcmp(color_name, "blue") == 0) return VGA_COLOR_BLUE;
    if (strcmp(color_name, "green") == 0) return VGA_COLOR_GREEN;
    if (strcmp(color_name, "cyan") == 0) return VGA_COLOR_CYAN;
    if (strcmp(color_name, "red") == 0) return VGA_COLOR_RED;
    if (strcmp(color_name, "magenta") == 0) return VGA_COLOR_MAGENTA;
    if (strcmp(color_name, "brown") == 0) return VGA_COLOR_BROWN;
    if (strcmp(color_name, "light_grey") == 0) return VGA_COLOR_LIGHT_GREY;
    if (strcmp(color_name, "dark_grey") == 0) return VGA_COLOR_DARK_GREY;
    if (strcmp(color_name, "light_blue") == 0) return VGA_COLOR_LIGHT_BLUE;
    if (strcmp(color_name, "light_green") == 0) return VGA_COLOR_LIGHT_GREEN;
    if (strcmp(color_name, "light_cyan") == 0) return VGA_COLOR_LIGHT_CYAN;
    if (strcmp(color_name, "light_red") == 0) return VGA_COLOR_LIGHT_RED;
    if (strcmp(color_name, "light_magenta") == 0) return VGA_COLOR_LIGHT_MAGENTA;
    if (strcmp(color_name, "yellow") == 0) return VGA_COLOR_LIGHT_BROWN;
    if (strcmp(color_name, "white") == 0) return VGA_COLOR_WHITE;
    return VGA_COLOR_LIGHT_GREY;
}

void cmd_color(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: color <foreground>\n");
        terminal_writestring("Example: color light_green\n");
        return;
    }
    
    char fg_name[32] = {0};
    int i = 0;
    
    while (args[i] && args[i] != ' ' && i < 31) {
        fg_name[i] = args[i];
        i++;
    }
    fg_name[i] = '\0';
    
    enum vga_color fg = parse_color(fg_name);
    
    shell_set_color(vga_entry_color(fg, VGA_COLOR_BLACK));
    terminal_writestring("Color changed successfully!\n");
}

// ═══════════════════════════════════════════════════════════════════
// sleep — wait N seconds
// ═══════════════════════════════════════════════════════════════════

void cmd_sleep(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: sleep <seconds>\n");
        return;
    }

    int secs = 0;
    int i = 0;
    while (args[i] >= '0' && args[i] <= '9') {
        secs = secs * 10 + (args[i] - '0');
        i++;
    }

    if (secs <= 0 || secs > 3600) {
        terminal_writestring("Usage: sleep <seconds> (1-3600)\n");
        return;
    }

    timer_wait((uint32_t)secs * TIMER_HZ);
}

void cmd_divan(void) {
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
    terminal_writestring("Ne\n");
}
