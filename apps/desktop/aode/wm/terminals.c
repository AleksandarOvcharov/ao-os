/* Terminals in windows: opening them, copying from them, pasting into them and typing commands for the user */
#include "ao.h"
#include "wm.h"
#include "keyboard.h"
#include "stdlib.h"
#include "string.h"

#define CTRL_C 3
#define CTRL_V 22
#define PIECE 200               /* less than the terminal's keys can hold */

static long desk(int what, uint64_t a, uint64_t b) { return syscall(SYS_DESKTOP, (uint64_t)what, a, b); }

static int pasting;             /* into this window, or 0 */
static char* text;              /* all that is pasted */
static uint32_t text_len, text_at;

static void paste_end(void) {
    free(text);
    text = 0;
    pasting = 0;
}

static void paste_start(int id) {
    int len = ao_clip_get(0, 0);
    if (len <= 0) return;
    text = malloc((size_t)len);
    if (!text) { taskbar_say("Not enough memory to paste"); return; }
    int now = ao_clip_get(text, (uint32_t)len);         /* a program may have changed it in between */
    text_len = (uint32_t)(now < len ? now : len);
    text_at = 0;
    pasting = id;
}

/* A drag with the left button selects while the shell is in front. 0: a program is, and the event is its own. */
int terminal_mouse(window_t* win, const mouse_event_t* e) {
    if (win->terminal & DESK_PROGRAM) return 0;
    int start = e->type == PRESSED && e->button == 1;
    if (start || (e->type == MOVED && (e->buttons & 1))) desk(start ? DESK_SELECT : DESK_SELECT_TO, (uint64_t)win->id, ao_xy(e->col, e->row));
    return 1;
}

void terminal_key(window_t* win, int k) {
    win->closing = 0;                           /* it still works for its user */
    paste_end();                                /* a key ends a paste: it may close what the text was for */
    long copied = k == CTRL_C ? desk(DESK_COPY, (uint64_t)win->id, 0) : 0;
    if (copied < 0) taskbar_say("Not enough memory to copy");
    if (k != KEY_PAGEUP && k != KEY_PAGEDOWN) desk(DESK_SELECT_NONE, (uint64_t)win->id, 0);
    if (copied) return;
    if (k == CTRL_V) paste_start(win->id);
    else sys_give_key(win->id, k);
}

/* The next piece of a paste, at most a line, once the last one was read. At the shell's prompt a paste ends with
 * its first line, before the Enter: what is pasted never runs as a command by itself. */
void terminal_paste(void) {
    window_t* win = pasting ? window_by_id(pasting) : 0;
    if (!win) { if (pasting) paste_end(); return; }
    if (win->terminal & DESK_KEYS) return;
    for (uint32_t end = text_at + PIECE, c; text_at < text_len && text_at < end; ) {
        text_at += (uint32_t)utf8_next(text + text_at, (int)(text_len - text_at), &c);
        if (c == '\n') {
            if (win->terminal & DESK_RUNNING) sys_give_key(win->id, '\n');
            else paste_end();
            return;
        }
        if (c == '\t') c = ' ';
        if (utf8_is_text(c)) sys_give_key(win->id, (int)c);     /* the others would be keys like Esc */
    }
    if (text_at == text_len) paste_end();
}

void terminal_show(void) { if (window_of(0)) wm_activate(window_of(0)->id); }

/* "Terminal 2", or the first number that is free. 0: no room. */
static window_t* open_new(void) {
    char title[] = "Terminal 2";
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    for (int taken = 1; taken; title[9] += (char)taken) {
        taken = 0;
        for (int i = 0; i < n && !taken; i++) taken = strcmp(stack[i]->title, title) == 0;
    }
    long id = desk(DESK_TERMINAL, (uintptr_t)title, 0);
    window_sync();
    return id < 0 ? 0 : window_by_id((int)id);
}

void terminal_new(void) {
    if (!open_new()) taskbar_say("No room for another terminal");
}

/* Types the command at a shell's prompt: of the terminal nearest to the front that waits for one, or a new one. */
int terminal_run(const char* cmdline) {
    window_t* stack[MAX_WINDOWS];
    window_t* win = 0;
    window_sync();                              /* one may have got a command just now */
    for (int i = window_stack(stack) - 1; i >= 0 && !win; i--)
        if ((stack[i]->terminal & (DESK_PROMPT | DESK_KEYS)) == DESK_PROMPT) win = stack[i];
    if (!win) win = open_new();
    if (!win) return -1;
    wm_activate(win->id);
    for (uint32_t u; *cmdline; ) {
        cmdline += utf8_next(cmdline, UTF8_MAX, &u);
        sys_give_key(win->id, (int)u);
    }
    sys_give_key(win->id, '\n');
    return 0;
}
