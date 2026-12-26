#ifndef AOUI_DRAW_H
#define AOUI_DRAW_H

/* Part of aoui.h, which includes it. */

/* ── Drawing ────────────────────────────────────────────────────────────── */

/* A flat box with an edge: something to press, or (field) to write or choose in. */
static inline void ui_box(int x, int y, int w, int h, int field) {
    ao_fill_rect(x, y, w, h, UI_SHADOW);
    ao_fill_rect(x + 1, y + 1, w - 2, h - 2, field ? UI_PAPER : UI_FACE);
}

/* How many characters s has: each takes 8 pixels. */
static inline int ui_places(const char* s) { return utf8_count(s, (int)ao_strlen(s)); }

/* The end of s, at most so many characters: what is seen of a text that somebody types. */
static inline const char* ui_tail(const char* s, int places) {
    int more = ui_places(s) - places;
    return more > 0 ? s + utf8_bytes(s, (int)ao_strlen(s), more) : s;
}

/* Exactly width characters: cut, or filled up with spaces. */
static inline void ui_text(int x, int y, const char* s, int width, uint32_t fg, uint32_t bg) {
    char line[255 * UTF8_MAX + 1];
    int n = 0;
    if (width > 255) width = 255;
    if (width <= 0) return;
    for (int i = 0; i < width; i++) {
        uint32_t u;
        int k = *s ? utf8_next(s, UTF8_MAX, &u) : 0;
        if (!k) line[n++] = ' ';
        while (k--) line[n++] = *s++;
    }
    line[n] = '\0';
    ao_draw_text(x, y, line, fg, bg);
}

#endif
