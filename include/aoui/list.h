#ifndef AOUI_LIST_H
#define AOUI_LIST_H

/* Part of aoui.h, which includes it. */

/* ── A list with a scroll bar ───────────────────────────────────────────── */

#define UI_ROW 18
#define UI_BAR 16

typedef struct {
    int x, y, w, h;
    int count, at, top;                     /* at: the chosen one */
    void (*text)(int i, char* out);         /* row i, at most 255 characters */
    int clicked_at, clicked;                /* for the double click */
} ui_list_t;

static inline int ui_list_rows(const ui_list_t* l) { int n = (l->h - 4) / UI_ROW; return n > 0 ? n : 1; }

/* Keeps at and top where there is something. */
static inline void ui_list_clamp(ui_list_t* l) {
    int last = l->count - ui_list_rows(l);
    if (l->at >= l->count) l->at = l->count - 1;
    if (l->at < 0) l->at = 0;
    if (l->top > last) l->top = last;
    if (l->top < 0) l->top = 0;
}

/* Scrolls until the chosen one can be seen. */
static inline void ui_list_show(ui_list_t* l) {
    ui_list_clamp(l);
    if (l->at < l->top) l->top = l->at;
    if (l->at >= l->top + ui_list_rows(l)) l->top = l->at - ui_list_rows(l) + 1;
}

/* Which part of count rows is seen, on a bar of h pixels. */
static inline void ui_draw_thumb(int x, int y, int h, int top, int rows, int count) {
    if (count <= rows) return;
    int size = (int)((long)h * rows / count);
    if (size < 12) size = 12;
    ui_box(x, y + (int)((long)(h - size) * top / (count - rows)), UI_BAR, size, 0);
}

static inline void ui_draw_list(ui_list_t* l) {
    int rows = ui_list_rows(l), inner = l->w - UI_BAR - 4;
    ui_list_clamp(l);
    ui_box(l->x, l->y, l->w, l->h, 1);
    ao_fill_rect(l->x + 2, l->y + 2, inner, l->h - 4, UI_PAPER);
    for (int i = l->top; i < l->count && i < l->top + rows; i++) {
        char line[256];
        int y = l->y + 2 + (i - l->top) * UI_ROW, on = i == l->at;
        l->text(i, line);
        if (on) ao_fill_rect(l->x + 2, y, inner, UI_ROW, UI_SELECT);
        ui_text(l->x + 6, y + 1, line, (inner - 8) / 8, on ? UI_SELECT_TEXT : UI_TEXT, on ? UI_SELECT : UI_PAPER);
    }
    ui_draw_thumb(l->x + l->w - UI_BAR - 2, l->y + 2, l->h - 4, l->top, rows, l->count);
}

/* Gives the list an event. 1: the chosen one was opened (Enter, double click). */
static inline int ui_list_event(ui_list_t* l, const ui_event_t* e) {
    int rows = ui_list_rows(l);
    if (e->type == UI_KEY) {
        if (e->key == '\n') return l->count > 0;
        if (e->key == AO_KEY_UP) l->at--;
        else if (e->key == AO_KEY_DOWN) l->at++;
        else if (e->key == AO_KEY_PAGEUP) l->at -= rows;
        else if (e->key == AO_KEY_PAGEDOWN) l->at += rows;
        else return 0;
        ui_list_show(l);
        return 0;
    }
    if (e->type == UI_MOUSE && e->mouse.type == AO_MOUSE_WHEEL) l->top += 3 * e->mouse.button;
    if (ui_hit(e, l->x + l->w - UI_BAR - 2, l->y, UI_BAR + 2, l->h))      /* above or below the middle */
        l->top += e->mouse.y < l->y + l->h / 2 ? -rows : rows;
    else if (ui_hit(e, l->x, l->y + 2, l->w, rows * UI_ROW)) {
        int i = l->top + (e->mouse.y - l->y - 2) / UI_ROW, now = ao_uptime();
        if (i < l->count) {
            int twice = l->clicked && i == l->at && now - l->clicked_at <= 50;
            l->at = i;
            l->clicked = !twice;
            l->clicked_at = now;
            return twice;
        }
    }
    ui_list_clamp(l);
    return 0;
}

#endif
