/* Small built-ins: clear, echo, about, color, sleep, calc, divan. */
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

// ═══════════════════════════════════════════════════════════════════
// calc — simple integer calculator
// ═══════════════════════════════════════════════════════════════════

void cmd_calc(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: calc <expr>  (e.g. calc 10 + 3)\n");
        terminal_writestring("Operators: + - * / %\n");
        return;
    }

    // Parse: number op number
    int i = 0;
    int neg1 = 0;

    // Skip spaces
    while (args[i] == ' ') i++;
    if (args[i] == '-') { neg1 = 1; i++; }

    long a = 0;
    if (args[i] < '0' || args[i] > '9') {
        terminal_writestring("Error: Expected number\n");
        return;
    }
    while (args[i] >= '0' && args[i] <= '9') { a = a * 10 + (args[i] - '0'); i++; }
    if (neg1) a = -a;

    while (args[i] == ' ') i++;

    char op = args[i++];
    if (op != '+' && op != '-' && op != '*' && op != '/' && op != '%') {
        terminal_writestring("Error: Unknown operator '");
        terminal_putchar(op);
        terminal_writestring("'\n");
        return;
    }

    while (args[i] == ' ') i++;
    int neg2 = 0;
    if (args[i] == '-') { neg2 = 1; i++; }

    long b = 0;
    if (args[i] < '0' || args[i] > '9') {
        terminal_writestring("Error: Expected number\n");
        return;
    }
    while (args[i] >= '0' && args[i] <= '9') { b = b * 10 + (args[i] - '0'); i++; }
    if (neg2) b = -b;

    long result;
    switch (op) {
        case '+': result = a + b; break;
        case '-': result = a - b; break;
        case '*': result = a * b; break;
        case '/':
            if (b == 0) { terminal_writestring("Error: Division by zero\n"); return; }
            result = a / b;
            break;
        case '%':
            if (b == 0) { terminal_writestring("Error: Division by zero\n"); return; }
            result = a % b;
            break;
        default: return;
    }

    uint8_t val = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t lbl = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    terminal_setcolor(lbl);
    terminal_writestring("= ");
    terminal_setcolor(val);

    if (result < 0) {
        terminal_putchar('-');
        result = -result;
    }
    print_uint32((uint32_t)result);

    terminal_setcolor(lbl);
    terminal_writestring("\n");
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
