/* The terminal in a window: the shell and text programs keep running in it */
#include "wm.h"
#include "keyboard.h"
#include "shell.h"
#include "termfont.h"
#include "vga.h"

#define COLS 80
#define ROWS 25
#define PAD  8                  /* around the text */

static window_t* win;

window_t* termwin(void) { return win; }

/* The 16 colors of the text screen (fb.c) and what they are here */
static const uint32_t colors[16][2] = {
    { 0x000000, C_TERM },   { 0x0000AA, 0x3D6BE0 }, { 0x00AA00, 0x4CB860 }, { 0x00AAAA, 0x38AEBF },
    { 0xAA0000, 0xD9534F }, { 0xAA00AA, 0xB267D6 }, { 0xAA5500, 0xD0893C }, { 0xAAAAAA, 0xD6DBE5 },
    { 0x555555, 0x7A8296 }, { 0x5555FF, 0x7C9CFF }, { 0x55FF55, 0x7EE787 }, { 0x55FFFF, 0x6CC7FF },
    { 0xFF5555, 0xFF7B72 }, { 0xFF55FF, 0xE08CFF }, { 0xFFFF55, 0xF2CC60 }, { 0xFFFFFF, 0xFFFFFF },
};

static uint32_t color(uint32_t rgb) {
    for (int i = 0; i < 16; i++) if (colors[i][0] == rgb) return colors[i][1];
    return rgb;
}

/* The terminal calls this for each cell that changed, possibly from an interrupt. */
static void cell(int row, int col, unsigned char ch, uint32_t fg, uint32_t bg) {
    int x = PAD + col * TERM_CELL_W, y = PAD + row * TERM_CELL_H;
    if (x + TERM_CELL_W > win->w || y + TERM_CELL_H > win->h) return;       /* a small screen */
    fg = color(fg);
    bg = color(bg);
    for (int i = 0; i < TERM_CELL_W * TERM_CELL_H; i++) {
        int two = termfont[ch][i / 2], light = i & 1 ? two & 15 : two >> 4;
        win->pixels[(y + i / TERM_CELL_W) * win->w + x + i % TERM_CELL_W] = mix_color(bg, fg, (uint32_t)light * 17);
    }
    window_damage_inside(win, x, y, TERM_CELL_W, TERM_CELL_H);
}

int termwin_open(void) {
    win = window_open("Terminal", COLS * TERM_CELL_W + 2 * PAD, ROWS * TERM_CELL_H + 2 * PAD, 0, 0);
    if (!win) return -1;
    for (int i = 0; i < win->w * win->h; i++) win->pixels[i] = C_TERM;
    window_damage(win);
    terminal_to_window(cell, COLS, ROWS);
    return 0;
}

void termwin_close(void) {
    terminal_to_window(0, 0, 0);
    window_remove(win);
    win = 0;
}

void termwin_cell(int x, int y, int* col, int* row) {
    *col = x < PAD ? 0 : (x - PAD) / TERM_CELL_W;
    *row = y < PAD ? 0 : (y - PAD) / TERM_CELL_H;
    if (*col >= COLS) *col = COLS - 1;
    if (*row >= ROWS) *row = ROWS - 1;
}

/* Types the command at the shell's prompt. -1 if something is running or half typed there. */
int termwin_run(const char* cmdline) {
    wm_activate(win->id);
    if (!shell_at_prompt()) return -1;
    while (*cmdline) keyboard_give((unsigned char)*cmdline++);
    keyboard_give('\n');
    return 0;
}
