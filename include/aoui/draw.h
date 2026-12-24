#ifndef AOUI_DRAW_H
#define AOUI_DRAW_H

/* Part of aoui.h, which includes it. */

/* ── Drawing ────────────────────────────────────────────────────────────── */

/* A grey box with 3D edges. */
static inline void ui_box(int x, int y, int w, int h, int pressed) {
    uint32_t light = pressed ? UI_SHADOW : UI_LIGHT, dark = pressed ? UI_LIGHT : UI_SHADOW;
    ao_fill_rect(x, y, w, h, UI_FACE);
    ao_fill_rect(x, y, w, 1, light);
    ao_fill_rect(x, y, 1, h, light);
    ao_fill_rect(x, y + h - 1, w, 1, dark);
    ao_fill_rect(x + w - 1, y, 1, h, dark);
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
