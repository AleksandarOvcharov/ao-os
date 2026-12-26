/* Copying from a terminal's window and pasting into it */
#include "../wm/wm.h"
#include "clipboard.h"
#include "utf8.h"
#include "keyboard.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"

#define CTRL_C 3
#define CTRL_V 22
#define PIECE 200               /* less than the terminal's keys can hold */

static terminal_t* pasting;    /* into this one, or 0 */
static uint32_t paste_at;

void termclip_reset(terminal_t* t) {
    if (pasting == t) pasting = 0;
    terminal_select_none(t);
}

/* A drag with the left button selects while the shell is in front. 0: a program is, and the event is its own. */
int termclip_mouse(terminal_t* t, const mouse_event_t* e) {
    if (t->foreground) return 0;
    int start = e->type == 2 && e->button == 1;
    if (start || (e->type == 1 && (e->buttons & 1))) terminal_select(t, e->col, e->row, start);
    return 1;
}

/* 1 if there was something selected. */
static int copy(const terminal_t* t) {
    uint32_t max = terminal_selected_max(t);
    if (!max) return 0;
    uint64_t pages = (max + PAGE_SIZE - 1) / PAGE_SIZE;
    char* text = (char*)(uintptr_t)pmm_alloc_pages(pages);
    uint32_t len = text ? terminal_selected(t, text, max) : 0;
    if (!text || (len && clipboard_set(text, len) != 0)) taskbar_say("Not enough memory to copy");
    if (text) pmm_free_pages((uint64_t)(uintptr_t)text, pages);
    return 1;
}

void termclip_key(window_t* win, int k) {
    terminal_t* t = win->term;
    win->closing = t->shell.closing = 0;        /* it still works for its user */
    pasting = 0;                                /* a key ends a paste: it may close what the text was for */
    int copied = k == CTRL_C && copy(t);
    if (k != KEY_PAGEUP && k != KEY_PAGEDOWN) terminal_select_none(t);
    if (copied) return;
    if (k == CTRL_C && t->foreground) { signal_post(process_get(t->foreground), SIGINT); return; }
    if (k == CTRL_V) { pasting = t; paste_at = 0; }
    else keyboard_give(t, k);
}

/* The next piece of a paste, at most a line, once the last one was read. At the shell's prompt a paste ends with
 * its first line, before the Enter: what is pasted never runs as a command by itself. */
void termclip_run(void) {
    char text[PIECE];
    terminal_t* t = pasting;
    if (!t || keyboard_given(t)) return;
    uint32_t n = clipboard_get(paste_at, text, PIECE);
    if (!n) pasting = 0;
    if (n == PIECE) n -= (uint32_t)utf8_unfinished(text, PIECE);        /* the rest of it comes with the next piece */
    uint32_t c;
    for (uint32_t i = 0, k; i < n; i += k) {
        k = (uint32_t)utf8_next(text + i, (int)(n - i), &c);
        paste_at += k;
        if (c == '\n') {
            if (t->shell.running) keyboard_give(t, '\n');
            else pasting = 0;
            return;
        }
        if (c == '\t') c = ' ';
        if (utf8_is_text(c)) keyboard_give(t, (int)c);      /* the others would be keys like Esc */
    }
}
