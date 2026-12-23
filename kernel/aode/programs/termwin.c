/* The terminal in a window: the shell and text programs keep running in it */
#include "../wm/wm.h"
#include "keyboard.h"
#include "shell.h"
#include "string.h"
#include "vga.h"

#define COLS 80
#define ROWS 25

static window_t* win;

window_t* termwin(void) { return win; }

/* The terminal calls this for each cell that changed, possibly from an interrupt. */
static void cell(int row, int col, unsigned char ch, uint32_t fg, uint32_t bg) {
    canvas_t c = { win->pixels, 0, 0, win->w, win->h };
    char s[2] = { (char)ch, 0 };
    canvas_fill(&c, col * 8, row * 16, 8, 16, bg);
    if (ch) canvas_text(&c, col * 8, row * 16, s, fg, bg);
    window_damage_inside(win, col * 8, row * 16, 8, 16);
}

int termwin_open(void) {
    win = window_open("Terminal", COLS * 8, ROWS * 16, 0, 0);
    if (!win) return -1;
    terminal_to_window(cell, COLS, ROWS);
    return 0;
}

void termwin_close(void) {
    termclip_reset();
    terminal_to_window(0, 0, 0);
    window_remove(win);
    win = 0;
}

void termwin_show(void) { wm_activate(win->id); }

/* Types the command at the shell's prompt. -1 if something is running or half typed there. */
int termwin_run(const char* cmdline) {
    termwin_show();
    if (!shell_at_prompt()) return -1;
    while (*cmdline) keyboard_give((unsigned char)*cmdline++);
    keyboard_give('\n');
    return 0;
}
