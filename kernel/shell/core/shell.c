/* The interactive shell: prompt, line input and the main loop. */
#include "shell_internal.h"
#include "keyboard.h"
#include "cp1251.h"
#include "fs.h"
#include "process.h"

char command_buffer[MAX_COMMAND_LENGTH];
int command_index = 0;
static uint8_t user_color = 0;

static volatile int waiting;                    /* at the prompt, not running a command */

static volatile int running;

int shell_is_running(void) { return running; }
int shell_at_prompt(void) { return waiting && command_index == 0; }

void shell_print_prompt(void) {
    uint8_t prompt_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    terminal_setcolor(prompt_color);
    terminal_writestring("AO-OS:");
    
    uint8_t path_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(path_color);
    terminal_writestring(fs_getcwd());
    
    terminal_setcolor(prompt_color);
    terminal_writestring("> ");
    terminal_setcolor(user_color);
}

void shell_clear_command(void) {
    memset(command_buffer, 0, MAX_COMMAND_LENGTH);
    command_index = 0;
    line_reset();
}

void shell_set_color(uint8_t color) {
    user_color = color;
    terminal_setcolor(color);
}

/* A red message; b, if given, follows a on the same line. */
void shell_error(const char* a, const char* b) {
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(a);
    if (b) terminal_writestring(b);
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

void shell_init(void) {
    terminal_clear();
    
    history_reset();
    
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    user_color = normal_color;
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Welcome to AO OS!\n");
    terminal_writestring("  Aleksandar Ovcharov's Operating System\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("\n");
    terminal_writestring("Type 'help' for available commands.\n");
    terminal_writestring("\n");
    
    shell_clear_command();
}

void shell_run(void) {
    shell_print_prompt();
    
    while (1) {
        unsigned char c = keyboard_getchar();

        if (c == 0) {
            waiting = 1;
            process_idle();
            continue;
        }
        
        if (c == KEY_PAGEUP) {
            terminal_scroll_up();
            continue;
        }
        
        if (c == KEY_PAGEDOWN) {
            terminal_scroll_down();
            continue;
        }
        
        if (c == KEY_UP) {
            history_up();
        } else if (c == KEY_DOWN) {
            history_down();
        } else if (c == KEY_LEFT) {
            line_move(-1);
        } else if (c == KEY_RIGHT) {
            line_move(1);
        } else if (c == '\t') {
            shell_complete();
        } else if (c == '\n') {
            line_end();
            terminal_putchar('\n');
            command_buffer[command_index] = '\0';
            history_add(command_buffer);
            waiting = 0;
            running = 1;
            shell_execute_command(command_buffer);
            running = 0;
            shell_clear_command();
            history_stop_browsing();
            shell_print_prompt();
        } else if (c == '\b') {
            line_erase(1);
        } else if (cp1251_is_text(c)) {
            line_insert((char)c);
        }
    }
}
