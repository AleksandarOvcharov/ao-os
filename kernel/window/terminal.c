/* Terminals in windows: the shells and text programs keep running in them. The first one is the whole
 * screen's, and always there; each other one has a shell of its own, which is the window's process.
 * The desktop gets their characters and draws them. */
#include "window.h"
#include "clipboard.h"
#include "keyboard.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"

#define COLS 80
#define ROWS 25
#define CTRL_C 3

/* A terminal calls this for each cell that changed, possibly from an interrupt. */
static void cell(void* window, int row, int col, unsigned char ch, uint32_t fg, uint32_t bg) {
    (void)ch; (void)fg; (void)bg;               /* the desktop reads terminal_t.shown */
    if (window) window_changed(window, col, row, 1, 1);
}

void termwin_open(void) {
    terminal_t* t = terminal_first();
    terminal_to_window(cell, 0, COLS, ROWS);
    t->window = window_open_terminal("Terminal", t, 0);     /* the first window of 16, and it takes no memory */
}

static void shell_main(void) {
    shell_reset();
    shell_run();
    process_exit(0);
}

window_t* termwin_new(const char* title) {
    terminal_t* t = terminal_new(COLS, ROWS, cell, 0);
    if (!t) return 0;
    process_t* p = process_create("terminal", (uint64_t)(uintptr_t)shell_main, 0);
    window_t* win = p ? window_open_terminal(title, t, p->pid) : 0;
    if (win) {
        p->term = t;
        t->window = win;
        process_detach(p->pid);
        process_activate(p->pid);
    } else {
        if (p) process_discard(p);
        terminal_free(t);
    }
    return win;
}

/* What still runs in the background there prints in the first terminal from now on. */
void termwin_gone(window_t* win) {
    terminal_t* t = win->term;
    process_t* list;
    if (t->foreground) signal_send(t->foreground, SIGTERM);
    uint64_t flags = process_table_lock();      /* one that is being made gets its parent's */
    int n = process_list(&list);
    for (int i = 0; i < n; i++) if (list[i].term == t) list[i].term = 0;
    process_table_unlock(flags);
    win->term = 0;
    terminal_free(t);
}

/* Its shell ends at the prompt: at once, or when the program there has ended, which is asked to. 1: a command keeps it open. */
int termwin_ask_close(window_t* win, int force) {
    terminal_t* t = win->term;
    t->shell.closing = 1;
    if (t->foreground) signal_send(t->foreground, force ? SIGKILL : SIGTERM);
    else return t->shell.running;
    return 0;
}

void termwin_key(window_t* win, int key) {
    terminal_t* t = win->term;
    t->shell.closing = 0;                       /* it still works for its user */
    if (key == CTRL_C && t->foreground) signal_send(t->foreground, SIGINT);
    else keyboard_give(t, key);
}

int termwin_copy(const terminal_t* t) {
    uint32_t max = terminal_selected_max(t);
    if (!max) return 0;
    uint64_t pages = (max + PAGE_SIZE - 1) / PAGE_SIZE;
    char* text = (char*)(uintptr_t)pmm_alloc_pages(pages);
    uint32_t len = text ? terminal_selected(t, text, max) : 0;
    int ok = text && (!len || clipboard_set(text, len) == 0);
    if (text) pmm_free_pages((uint64_t)(uintptr_t)text, pages);
    return ok ? 1 : -1;
}
