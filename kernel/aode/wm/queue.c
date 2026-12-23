/* The keys and mouse events that wait for a window's program, and asking it to end */
#include "wm.h"
#include "entropy.h"
#include "ksignal.h"
#include "process.h"

void window_push_event(window_t* win, const mouse_event_t* e) {
    uint64_t flags = arch_irq_save();
    int last = (win->ev_head + WQUEUE - 1) % WQUEUE, next = (win->ev_head + 1) % WQUEUE;
    if (e->type == 1 && win->ev_head != win->ev_tail && win->events[last].type == 1) win->events[last] = *e;
    else if (next != win->ev_tail) { win->events[win->ev_head] = *e; win->ev_head = next; }
    arch_irq_restore(flags);
}

int window_pop_event(window_t* win, mouse_event_t* out) {
    if (win->ev_head == win->ev_tail) return 0;
    *out = win->events[win->ev_tail];
    win->ev_tail = (win->ev_tail + 1) % WQUEUE;
    if (out->type == 2) win->closing = 0;           /* a button: it still works for its user */
    return 1;
}

void window_push_key(window_t* win, uint8_t key) {
    uint64_t flags = arch_irq_save();
    int next = (win->key_head + 1) % WQUEUE;
    if (next != win->key_tail) { win->keys[win->key_head] = key; win->key_head = next; }
    arch_irq_restore(flags);
}

uint8_t window_pop_key(window_t* win) {
    if (win->key_head == win->key_tail) return 0;
    uint8_t key = win->keys[win->key_tail];
    win->key_tail = (win->key_tail + 1) % WQUEUE;
    win->closing = 0;
    return key;
}

/* The first terminal is only put away: the machine's shell lives in it. A program is asked to
 * end, and made to end the second time, unless it took a key or a click since
 * then: it may have asked about unsaved text and been told to stay. */
void window_ask_close(window_t* win) {
    if (!win->pid) { wm_minimize(win->id); return; }
    if (win->term) { termwin_ask_close(win); return; }
    signal_post(process_get(win->pid), win->closing ? SIGKILL : SIGTERM);
    win->closing = 1;
}
