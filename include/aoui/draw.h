#ifndef AOUI_DRAW_H
#define AOUI_DRAW_H

/* Part of aoui.h, which includes it. */

/* ── Drawing ────────────────────────────────────────────────────────────── */

/* A flat box with an edge: something to press, or (field) to write or choose in. */
static inline void ui_box(int x, int y, int w, int h, int field) {
    ao_fill_rect(x, y, w, h, UI_SHADOW);
    ao_fill_rect(x + 1, y + 1, w - 2, h - 2, field ? UI_PAPER : UI_FACE);
}

/* Exactly width characters: cut, or filled up with spaces. */
static inline void ui_text(int x, int y, const char* s, int width, uint32_t fg, uint32_t bg) {
    char line[256];
    if (width > 255) width = 255;
    if (width <= 0) return;
    for (int i = 0; i < width; i++) line[i] = *s ? *s++ : ' ';
    line[width] = '\0';
    ao_draw_text(x, y, line, fg, bg);
}

#endif
