#ifndef AOUI_BUTTON_H
#define AOUI_BUTTON_H

/* Part of aoui.h, which includes it. */

/* ── Buttons ────────────────────────────────────────────────────────────── */

#define UI_BUTTON_H 24

typedef struct { int x, y, w; const char* label; } ui_button_t;

static inline int ui_label_w(const char* label) { return (int)ao_strlen(label) * 8 + 24; }

static inline void ui_draw_button(const ui_button_t* b) {
    ui_box(b->x, b->y, b->w, UI_BUTTON_H, 0);
    ao_draw_text(b->x + (b->w - (int)ao_strlen(b->label) * 8) / 2, b->y + 4, b->label, UI_TEXT, UI_FACE);
}

/* The left button went down inside this area. */
static inline int ui_hit(const ui_event_t* e, int x, int y, int w, int h) {
    return e->type == UI_MOUSE && e->mouse.type == AO_MOUSE_PRESSED && e->mouse.button == AO_MOUSE_LEFT
        && e->mouse.x >= x && e->mouse.x < x + w && e->mouse.y >= y && e->mouse.y < y + h;
}

static inline int ui_clicked(const ui_event_t* e, const ui_button_t* b) {
    return ui_hit(e, b->x, b->y, b->w, UI_BUTTON_H);
}

/* Buttons side by side from x on. labels: "One|Two|Three". Returns how many. */
static inline int ui_row(ui_button_t* out, int max, int x, int y, char* labels) {
    int n = 0;
    while (*labels && n < max) {
        char* end = labels;
        while (*end && *end != '|') end++;
        int more = *end == '|';
        *end = '\0';
        out[n] = (ui_button_t){ x, y, ui_label_w(labels), labels };
        x += out[n++].w + 6;
        labels = end + more;
    }
    return n;
}

#endif
