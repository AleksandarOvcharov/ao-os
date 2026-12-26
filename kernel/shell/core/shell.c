/* The interactive shell: prompt, line input and the main loop. */
#include "shell_internal.h"
#include "terminal.h"
#include "ksignal.h"
#include "keyboard.h"
#include "utf8.h"
#include "fs.h"
#include "process.h"

shell_t* shell_self(void) { return &terminal_current()->shell; }

int shell_at_prompt(const shell_t* sh) { return sh->waiting && sh->length == 0; }

void shell_print_prompt(void) {
    uint8_t prompt_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    terminal_setcolor(prompt_color);
    terminal_writestring("AO-OS:");
    
    uint8_t path_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(path_color);
    terminal_writestring(fs_getcwd());
    
    terminal_setcolor(prompt_color);
    terminal_writestring("> ");
    terminal_setcolor(shell_self()->color);
}

void shell_clear_command(void) {
    shell_t* sh = shell_self();
    memset(sh->line, 0, MAX_COMMAND_LENGTH);
    sh->length = sh->at = 0;
}

void shell_set_color(uint8_t color) {
    shell_self()->color = color;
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

void shell_reset(void) {
    shell_set_color(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    terminal_clear();
    history_reset();
    fs_chdir(process_get_current()->home);
    shell_clear_command();
}

void shell_init(void) {
    shell_reset();
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Welcome to AO OS!\n");
    terminal_writestring("  Aleksandar Ovcharov's Operating System\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(normal_color);
    terminal_writestring("\n");
    terminal_writestring("Type 'help' for available commands.\n");
    terminal_writestring("\n");
}

void shell_run(void) {
    shell_t* sh = shell_self();
    shell_print_prompt();
    
    while (1) {
        int c = keyboard_getchar();

        if (c == 0) {
            if (sh->closing) return;
            sh->waiting = 1;
            signal_interrupted();               /* kill ends the shell of a window */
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
            line_left();
        } else if (c == KEY_RIGHT) {
            line_right();
        } else if (c == KEY_HOME) {
            line_go(0);
        } else if (c == KEY_END) {
            line_end();
        } else if (c == KEY_DELETE) {
            int at = sh->at;
            line_right();
            line_erase(sh->at - at);
        } else if (c == '\t') {
            shell_complete();
        } else if (c == '\n') {
            line_end();
            terminal_putchar('\n');
            sh->line[sh->length] = '\0';
            history_add(sh->line);
            sh->waiting = 0;
            sh->running = 1;
            if (fs_cwd_lost()) shell_error("This folder was removed. The command was not run.", 0);
            else shell_execute_command(sh->line);
            sh->running = 0;
            terminal_current()->rest_len = 0;
            shell_clear_command();
            history_stop_browsing();
            shell_print_prompt();
        } else if (c == '\b') {
            if (sh->at) line_erase(utf8_before(sh->line, sh->at));
        } else if (utf8_is_text((uint32_t)c)) {
            char text[UTF8_MAX + 1];
            text[utf8_put((uint32_t)c, text)] = '\0';
            line_insert(text);
        }
    }
}
