/* Where keys and mouse events go: the bar, the frames, the windows or the desktop */
#include "wm.h"
#include "bar.h"
#include "keyboard.h"
#include "ksignal.h"
#include "clipboard.h"
#include "timer.h"

static window_t* held;          /* the window a button went down in: it gets everything until the release */
static int action;              /* HIT_TITLE: moving it, HIT_RESIZE, HIT_INSIDE: its program's */
static int moved;               /* the title was pulled, not only pressed */
static int title_id;            /* the window whose title was clicked last, and when: for the double click */
static uint32_t title_at;
static int screen_w, screen_h;
static int grab_x, grab_y;      /* moving: pointer minus corner; resizing: pointer minus size */

void input_reset(int w, int h) { popup_close(); rest_end(); held = 0; title_id = 0; screen_w = w; screen_h = h; }

static void to_program(window_t* win, const mouse_event_t* e) {
    mouse_event_t r = *e;
    r.x -= win->x + BORDER;
    r.y -= win->y + BORDER + TITLE_H;
    r.col = r.x / 8;
    r.row = r.y / 16;
    if (!win->pid) termwin_cell(r.x, r.y, &r.col, &r.row);
    window_push_event(win, &r);
}

static int still_there(const window_t* win) {
    window_t* stack[MAX_WINDOWS];
    int n = window_stack(stack);
    for (int i = 0; i < n; i++) if (stack[i] == win) return 1;
    return 0;
}

static void dragged(const mouse_event_t* e) {
    if (action == HIT_TITLE) {
        if (held->maximized) {                                  /* pulled off: the old size, under the pointer */
            int wide = held->w, dx = e->x - held->x - grab_x, dy = e->y - held->y - grab_y;
            if (dx * dx + dy * dy < 36) return;                 /* only a click */
            window_maximize(held);
            grab_x = grab_x * held->w / wide;
        }
        moved = 1;
        window_damage(held);
        held->x = e->x - grab_x;
        held->y = e->y - grab_y < 0 ? 0 : e->y - grab_y;        /* the title stays reachable */
        window_damage(held);
    } else if (action == HIT_RESIZE) {
        held->maximized = 0;
        window_resize(held, e->x - grab_x, e->y - grab_y);
    } else {
        to_program(held, e);
    }
}

static void mouse(const mouse_event_t* e) {
    static int waking;                                          /* the button that ended the rest does nothing else */
    if (rest_is_on()) {
        if (e->type == PRESSED) { rest_end(); waking = 1; }
        return;
    }
    if (waking) {
        if (!e->buttons) waking = 0;
        return;
    }
    if (held && !still_there(held)) held = 0;
    if (held) {
        if (e->type == MOVED || action == HIT_INSIDE) dragged(e);
        if (e->type == RELEASED && !e->buttons) {
            if (action == HIT_TITLE && moved) {                 /* let go at an edge: it takes that half, or everything */
                if (e->x <= 1) window_place(held, PLACE_LEFT);
                else if (e->x >= screen_w - 2) window_place(held, PLACE_RIGHT);
                else if (e->y <= 1) window_place(held, PLACE_ALL);
            }
            held = 0;
        }
        return;
    }
    if (popup_mouse(e) || taskbar_mouse(e)) return;
    window_t* win = window_at(e->x, e->y);
    if (!win) {
        if (e->type == PRESSED && e->button == 2) popup_open(e->x, e->y, screen_w, screen_h);
        else desktop_mouse(e);
        return;
    }

    int hit = frame_hit(win, e->x, e->y);
    if (e->type == PRESSED) {
        wm_activate(win->id);
        if (hit == HIT_CLOSE) { window_ask_close(win); return; }
        if (hit == HIT_MINIMIZE) { wm_minimize(win->id); return; }
        if (hit == HIT_MAXIMIZE) { window_maximize(win); return; }
        if (hit == HIT_TITLE) {
            int twice = title_id == win->id && timer_get_ticks() - title_at <= TIMER_HZ / 2;
            title_id = twice ? 0 : win->id;
            title_at = timer_get_ticks();
            if (twice) { window_maximize(win); return; }
        }
        held = win;
        moved = 0;
        action = hit;
        grab_x = e->x - (hit == HIT_RESIZE ? win->w : win->x);
        grab_y = e->y - (hit == HIT_RESIZE ? win->h : win->y);
    }
    if (hit == HIT_INSIDE) to_program(win, e);
}

/* Ctrl+V in the terminal types what was copied, up to the end of its first line: nothing runs by itself. */
static void paste(void) {
    char text[200];
    int n = clipboard_get(text, sizeof text);
    for (int i = 0; i < n && text[i] >= ' ' && text[i] < 127; i++) keyboard_give((unsigned char)text[i]);
}

static void key(uint8_t k) {
    window_t* win = window_focused();
    if (k == KEY_ALT_TAB) {
        if (window_next()) wm_activate(window_next()->id);
    } else if (!win) {
        return;
    } else if (k == KEY_ALT_F4) {
        window_ask_close(win);
    } else if (win->pid) {
        window_push_key(win, layout_key(k));
    } else if (k == 22) {
        paste();
    } else if (k != 3 || !signal_interrupt_foreground()) {      /* Ctrl+C in the terminal */
        keyboard_give(keyboard_plain(k));
    }
}

void input_run(void) {
    mouse_event_t e;
    while (mouse_next_event(&e)) mouse(&e);
    for (uint8_t k; (k = keyboard_take()) != 0; ) {
        if (rest_is_on()) rest_end();
        else if (k == KEY_ALT_SHIFT) tray_language();
        else if (k == KEY_PRINT) screenshot(screen_w, screen_h);
        else if (k == KEY_WIN) { popup_close(); tray_press(-1); menu_toggle(); }
        else if (k == KEY_WIN_D) window_show_desktop();
        else if (k == KEY_WIN_L) rest_start(screen_w, screen_h);
        else if (popup_key(k)) {}
        else if (!taskbar_key(layout_key(k))) key(k);           /* the terminal stays English: its commands are */
    }
}
