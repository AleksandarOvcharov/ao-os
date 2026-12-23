/* calc: one operation on two whole numbers. */
#include "commands_internal.h"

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
