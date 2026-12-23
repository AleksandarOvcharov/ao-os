/* Terminals in windows: the shells and text programs keep running in them. The first one is the whole
 * screen's, and always there; each other one has a shell of its own, which is the window's process. */
#include "../wm/wm.h"
#include "entropy.h"
#include "keyboard.h"
#include "ksignal.h"
#include "process.h"
#include "string.h"

#define COLS 80
#define ROWS 25

/* A terminal calls this for each cell that changed, possibly from an interrupt. */
static void cell(void* window, int row, int col, unsigned char ch, uint32_t fg, uint32_t bg) {
    window_t* win = window;
    canvas_t c = { win->pixels, 0, 0, win->w, win->h };
    char s[2] = { (char)ch, 0 };
    canvas_fill(&c, col * 8, row * 16, 8, 16, bg);
    if (ch) canvas_text(&c, col * 8, row * 16, s, fg, bg);
    window_damage_inside(win, col * 8, row * 16, 8, 16);
}

int termwin_open(void) {
    window_t* win = window_open("Terminal", COLS * 8, ROWS * 16, 0, 0);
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
    window_t* win = p ? window_open(title, COLS * 8, ROWS * 16, p->pid, 0) : 0;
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
