/* Drawing into memory: rectangles, text and pictures, cut to the canvas */
#include "../aode_internal.h"
#include "gfx.h"
#include "termfont.h"

/* Cuts the rectangle to the canvas and makes x, y relative to it. 0 if nothing is left. */
static int clip(const canvas_t* c, int* x, int* y, int* w, int* h) {
    int x1 = *x + *w, y1 = *y + *h;
    if (*x < c->x) *x = c->x;
    if (*y < c->y) *y = c->y;
    if (x1 > c->x + c->w) x1 = c->x + c->w;
    if (y1 > c->y + c->h) y1 = c->y + c->h;
    *w = x1 - *x;
    *h = y1 - *y;
    *x -= c->x;
    *y -= c->y;
    return *w > 0 && *h > 0;
}

void canvas_fill(canvas_t* c, int x, int y, int w, int h, uint32_t rgb) {
    if (!clip(c, &x, &y, &w, &h)) return;
    for (int j = 0; j < h; j++) {
        uint32_t* p = c->pixels + (y + j) * c->w + x;
        for (int i = 0; i < w; i++) p[i] = rgb;
    }
}

void canvas_blit(canvas_t* c, int x, int y, int w, int h, const uint32_t* pixels) {
    int cx = x, cy = y, cw = w, ch = h;
    if (!clip(c, &cx, &cy, &cw, &ch)) return;
    const uint32_t* src = pixels + (cy + c->y - y) * w + (cx + c->x - x);
    for (int j = 0; j < ch; j++) {
        uint32_t* p = c->pixels + (cy + j) * c->w + cx;
        for (int i = 0; i < cw; i++) p[i] = src[j * w + i];
    }
}

/* Text in one of the fonts of termfont.h, whose letters are w x h; from: its first one, which is the letter first. */
static void letters(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg, const uint8_t* from, int first, int w, int h) {
    if (y >= c->y + c->h || y + h <= c->y) return;
    for (uint32_t u; *s && x < c->x + c->w; x += w) {
        s += utf8_next(s, UTF8_MAX, &u);
        if (x + w <= c->x) continue;
        const uint8_t* glyph = from + (glyph_of(u) - first) * (w * h / 2);
        for (int i = 0; i < w * h; i++) {
            int px = x + i % w - c->x, py = y + i / w - c->y, two = glyph[i / 2];
            if (px < 0 || px >= c->w || py < 0 || py >= c->h) continue;
            uint32_t* p = &c->pixels[py * c->w + px];
            *p = mix_color(bg == NO_COLOR ? *p : bg, fg, (uint32_t)(i & 1 ? two & 15 : two >> 4) * 17);
        }
    }
}

void canvas_text(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    letters(c, x, y, s, fg, bg, textfont[0], 0, 8, 16);
}

void canvas_letters(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    letters(c, x, y, s, fg, NO_COLOR, termfont[0], 0, TERM_CELL_W, TERM_CELL_H);
}

void canvas_clock(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    letters(c, x, y, s, fg, NO_COLOR, clockfont[0], '0', CLOCK_W, CLOCK_H);
}

void canvas_date(canvas_t* c, int x, int y, const char* s, uint32_t fg) {
    letters(c, x, y, s, fg, NO_COLOR, datefont[0], ' ', DATE_W, DATE_H);
}

void canvas_tint(canvas_t* c, int x, int y, int w, int h, uint32_t rgb, uint32_t alpha) {
    if (!clip(c, &x, &y, &w, &h)) return;
    for (int j = 0; j < h; j++) {
        uint32_t* p = c->pixels + (y + j) * c->w + x;
        for (int i = 0; i < w; i++) p[i] = mix_color(p[i], rgb, alpha);
    }
}
