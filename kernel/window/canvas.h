#ifndef CANVAS_H
#define CANVAS_H

/* Drawing into memory: for programs' windows in the kernel, and for the desktop, which is built with canvas.c too.
 *
 * A canvas is a piece of the screen or a window: pixels[0] is at (x, y). Draw with its coordinates; what falls outside
 * is cut off. The desktop's picture is put together in strips, so a draw function runs several times for one update
 * and must draw the same thing each time. Colors are 0x00RRGGBB. */

#include <stdint.h>

typedef struct {
    uint32_t* pixels;
    int x, y, w, h;
} canvas_t;

#define NO_COLOR 0xFFFFFFFFu    /* as a background: leave what is there */

void canvas_fill(canvas_t* c, int x, int y, int w, int h, uint32_t rgb);
void canvas_text(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg);   /* 8x16 */
void canvas_blit(canvas_t* c, int x, int y, int w, int h, const uint32_t* pixels);
void canvas_tint(canvas_t* c, int x, int y, int w, int h, uint32_t rgb, uint32_t alpha);        /* 0..255 of rgb over what is there */
/* One letter of w x h, two pixels in a byte, 0 (nothing) to 15. */
void canvas_glyph(canvas_t* c, int x, int y, const uint8_t* glyph, int w, int h, uint32_t fg, uint32_t bg);
/* Text in a font of such letters. from: its first one, which is the letter `first`, in the order of cp1251.h. */
void canvas_letters_of(canvas_t* c, int x, int y, const char* s, uint32_t fg, uint32_t bg, const uint8_t* from, int first, int w, int h);

static inline uint32_t mix_color(uint32_t under, uint32_t over, uint32_t alpha) {     /* alpha 0..255 */
    uint32_t a = alpha + (alpha >> 7), b = 256 - a;             /* 0..256; red and blue together, then green */
    return (((under & 0xFF00FF) * b + (over & 0xFF00FF) * a) >> 8 & 0xFF00FF) | (((under & 0x00FF00) * b + (over & 0x00FF00) * a) >> 8 & 0x00FF00);
}

/* textfont.c: the letters of include/cp1251.h, made by tools/termfont.py */
extern const uint8_t textfont[256][8 * 16 / 2];

#endif
