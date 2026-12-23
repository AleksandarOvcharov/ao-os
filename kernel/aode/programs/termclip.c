/* Copying from the terminal's window and pasting into it */
#include "../wm/wm.h"
#include "clipboard.h"
#include "cp1251.h"
#include "keyboard.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"
#include "shell.h"
#include "vga.h"

#define CTRL_C 3
#define CTRL_V 22
#define PIECE 200               /* less than the terminal's keys can hold */

static int pasting;
static uint32_t paste_at;

void termclip_reset(void) {
    pasting = 0;
    terminal_select_none();
}

/* A drag with the left button selects while the shell is in front. 0: a program is, and the event is its own. */
int termclip_mouse(const mouse_event_t* e) {
    if (process_foreground()) return 0;
    int start = e->type == 2 && e->button == 1;
    if (start || (e->type == 1 && (e->buttons & 1))) terminal_select((e->x + 4) / 8, e->y < 0 ? 0 : e->y / 16, start);
    return 1;
}

/* 1 if there was something selected. */
static int copy(void) {
    uint32_t max = terminal_selected_max();
    if (!max) return 0;
    uint64_t pages = (max + PAGE_SIZE - 1) / PAGE_SIZE;
    char* text = (char*)(uintptr_t)pmm_alloc_pages(pages);
    uint32_t len = text ? terminal_selected(text, max) : 0;
    if (!text || (len && clipboard_set(text, len) != 0)) taskbar_say("Not enough memory to copy");
    if (text) pmm_free_pages((uint64_t)(uintptr_t)text, pages);
    return 1;
}

void termclip_key(uint8_t k) {
    pasting = 0;                                /* a key ends a paste: it may close what the text was for */
    int copied = k == CTRL_C && copy();
    if (k != KEY_PAGEUP && k != KEY_PAGEDOWN) terminal_select_none();
    if (copied || (k == CTRL_C && signal_interrupt_foreground())) return;
    if (k == CTRL_V) { pasting = 1; paste_at = 0; }
    else keyboard_give(k);
}

/* The next piece of a paste, at most a line, once the last one was read. At the shell's prompt a paste ends with
 * its first line, before the Enter: what is pasted never runs as a command by itself. */
void termclip_run(void) {
    char text[PIECE];
    if (!pasting || keyboard_given()) return;
    uint32_t n = clipboard_get(paste_at, text, PIECE);
    if (!n) pasting = 0;
    for (uint32_t i = 0; i < n; i++) {
        char c = text[i];
        paste_at++;
        if (c == '\n') {
            if (shell_is_running()) keyboard_give(c);
            else pasting = 0;
            return;
        }
        if (c == '\t') c = ' ';
        if (cp1251_is_text((unsigned char)c)) keyboard_give((unsigned char)c);      /* the others would be keys like Esc */
    }
}
