/* Drawing into memory: rectangles, text and pictures, cut to the canvas */
#include "canvas.h"
#include "gfx.h"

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

void canvas_glyph(canvas_t* c, int x, int y, const uint8_t* glyph, int w, int h, uint32_t fg, uint32_t bg) {
    int top = y < c->y ? c->y - y : 0, end = y + h > c->y + c->h ? c->y + c->h - y : h;
    int left = x < c->x ? c->x - x : 0, right = x + w > c->x + c->w ? c->x + c->w - x : w;
    for (int j = top; j < end; j++) {
        uint32_t* p = c->pixels + (y + j - c->y) * c->w + (x - c->x);
        for (int i = left; i < right; i++) {
            int at = j * w + i, two = glyph[at / 2];
            p[i] = mix_color(bg == NO_COLOR ? p[i] : bg, fg, (uint32_t)(at & 1 ? two & 15 : two >> 4) * 17);
        }
    }
}

void canvas_letters_of(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg, const uint8_t* from, int first, int w, int h) {
    if (y >= c->y + c->h || y + h <= c->y) return;
    for (uint32_t u; *s && x < c->x + c->w; x += w) {
        s += utf8_next(s, UTF8_MAX, &u);
        if (x + w > c->x) canvas_glyph(c, x, y, from + (glyph_of(u) - first) * (w * h / 2), w, h, fg, bg);
    }
}

void canvas_text(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    canvas_letters_of(c, x, y, s, fg, bg, textfont[0], 0, 8, 16);
}

void canvas_tint(canvas_t* c, int x, int y, int w, int h, uint32_t rgb, uint32_t alpha) {
    if (!clip(c, &x, &y, &w, &h)) return;
    for (int j = 0; j < h; j++) {
        uint32_t* p = c->pixels + (y + j) * c->w + x;
        for (int i = 0; i < w; i++) p[i] = mix_color(p[i], rgb, alpha);
    }
}
