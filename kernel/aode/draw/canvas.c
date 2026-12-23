/* Drawing into memory: rectangles, text and pictures, cut to the canvas */
#include "../aode_internal.h"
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

/* Text cut to max characters. */
void canvas_label(canvas_t* c, int x, int y, const char* s, int max, uint32_t fg) {
    char cut[40];
    if (max > (int)sizeof cut - 1) max = sizeof cut - 1;
    int n = 0;
    while (n < max && s[n]) { cut[n] = s[n]; n++; }
    cut[n] = '\0';
    canvas_text(c, x, y, cut, fg, NO_COLOR);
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

void canvas_text(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    if (y >= c->y + c->h || y + 16 <= c->y) return;
    const uint8_t* font = gfx_font();
    for (; *s; s++, x += 8) {
        if (x >= c->x + c->w) return;
        if (x + 8 <= c->x) continue;
        const uint8_t* glyph = font + (unsigned char)*s * 16;
        for (int j = 0; j < 16; j++) {
            int py = y + j - c->y;
            if (py < 0 || py >= c->h) continue;
            for (int i = 0; i < 8; i++) {
                int px = x + i - c->x;
                if (px < 0 || px >= c->w) continue;
                uint32_t rgb = glyph[j] & (0x80 >> i) ? fg : bg;
                if (rgb != NO_COLOR) c->pixels[py * c->w + px] = rgb;
            }
        }
    }
}

void canvas_box(canvas_t* c, int x, int y, int w, int h, int pressed) {
    uint32_t light = pressed ? C_SHADOW : C_LIGHT, dark = pressed ? C_LIGHT : C_SHADOW;
    canvas_fill(c, x, y, w, h, C_FACE);
    canvas_fill(c, x, y, w, 1, light);
    canvas_fill(c, x, y, 1, h, light);
    canvas_fill(c, x, y + h - 1, w, 1, dark);
    canvas_fill(c, x + w - 1, y, 1, h, dark);
}
