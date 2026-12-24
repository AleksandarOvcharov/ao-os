/* Terminals in windows: the shells and text programs keep running in them. The first one is the whole
 * screen's, and always there; each other one has a shell of its own, which is the window's process. */
#include "../wm/wm.h"
#include "entropy.h"
#include "keyboard.h"
#include "ksignal.h"
#include "process.h"
#include "string.h"
#include "../draw/termfont.h"

#define COLS 80
#define ROWS 25
#define PAD  8                  /* around the text */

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

/* A terminal calls this for each cell that changed, possibly from an interrupt. */
static void cell(void* window, int row, int col, unsigned char ch, uint32_t fg, uint32_t bg) {
    window_t* win = window;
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

/* A window for a terminal; pid: its shell, 0 the first terminal's. */
static window_t* terminal_window(const char* title, uint64_t pid) {
    window_t* win = window_open(title, COLS * TERM_CELL_W + 2 * PAD, ROWS * TERM_CELL_H + 2 * PAD, pid, 0);
    for (int i = 0; win && i < win->w * win->h; i++) win->pixels[i] = C_TERM;
    return win;
}

void termwin_cell(int x, int y, int* col, int* row) {
    *col = x < PAD ? 0 : (x - PAD) / TERM_CELL_W;
    *row = y < PAD ? 0 : (y - PAD) / TERM_CELL_H;
    if (*col >= COLS) *col = COLS - 1;
    if (*row >= ROWS) *row = ROWS - 1;
}

int termwin_open(void) {
    window_t* win = terminal_window("Terminal", 0);
    if (!win) return -1;
    win->term = terminal_first();
    terminal_to_window(cell, win, COLS, ROWS);
    return 0;
}

void termwin_close(void) {
    window_t* win = terminal_first()->window;
    termclip_reset(terminal_first());
    terminal_to_window(0, 0, 0, 0);
    window_remove(win);
}

void termwin_show(void) { wm_activate(((window_t*)terminal_first()->window)->id); }

static void shell_main(void) {
    shell_reset();
    shell_run();
    process_exit(0);
}

/* "Terminal 2", or the first number that is free. */
static void name_it(char* title) {
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack), taken = 1;
    strcpy(title, "Terminal 2");
    for (; taken; title[9] += (char)taken) {
        taken = 0;
        for (int i = 0; i < n && !taken; i++) taken = strcmp(stack[i]->title, title) == 0;
    }
}

static window_t* open_new(void) {
    char title[32];
    name_it(title);
    terminal_t* t = terminal_new(COLS, ROWS, cell, 0);
    if (!t) return 0;
    uint64_t flags = arch_irq_save();           /* its shell is ready to run at once */
    process_t* p = process_create("terminal", (uint64_t)(uintptr_t)shell_main, 0);
    window_t* win = p ? terminal_window(title, p->pid) : 0;
    if (p) process_detach(p->pid);
    if (win) {
        p->term = win->term = t;
        t->window = win;
    } else {
        if (p) process_terminate(p->pid);
        terminal_free(t);
    }
    arch_irq_restore(flags);
    return win;
}

void termwin_new(void) {
    if (!open_new()) taskbar_say("No room for another terminal");
}

/* What still runs in the background there prints in the first terminal from now on. */
void termwin_gone(window_t* win) {
    terminal_t* t = win->term;
    process_t* list;
    int n = process_list(&list);
    termclip_reset(t);
    uint64_t flags = arch_irq_save();
    if (t->foreground) signal_post(process_get(t->foreground), SIGTERM);
    for (int i = 0; i < n; i++) if (list[i].term == t) list[i].term = 0;
    win->term = 0;
    arch_irq_restore(flags);
    terminal_free(t);
}

/* Its shell ends at the prompt: at once, or when the program there has ended, which is asked to. */
void termwin_ask_close(window_t* win) {
    terminal_t* t = win->term;
    t->shell.closing = 1;
    if (t->foreground) signal_post(process_get(t->foreground), win->closing ? SIGKILL : SIGTERM);
    else if (t->shell.running) taskbar_say("It closes when its command ends");
    win->closing = 1;
}

/* Types the command at a shell's prompt: of the terminal nearest to the front that waits for one, or a new one. */
int termwin_run(const char* cmdline) {
    window_t* stack[MAX_WINDOWS];
    window_t* win = 0;
    for (int i = window_stack(stack) - 1; i >= 0 && !win; i--)
        if (stack[i]->term && shell_at_prompt(&stack[i]->term->shell) && !keyboard_given(stack[i]->term)) win = stack[i];
    if (!win) win = open_new();
    if (!win) return -1;
    wm_activate(win->id);
    while (*cmdline) keyboard_give(win->term, (unsigned char)*cmdline++);
    keyboard_give(win->term, '\n');
    return 0;
}
