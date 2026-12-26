#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include "cp1251.h"

/* The fonts have 256 glyphs in the order of cp1251.h. Where that page has nothing is the sign for what they do not have. */
#define GLYPH_UNKNOWN 0x98

static inline uint8_t glyph_of(uint32_t character) {
    if (character == 0x40D) character = 0x418;      /* the Bulgarian letter with an accent, which that page lacks */
    if (character == 0x45D) character = 0x438;
    int glyph = cp1251_from_unicode(character);
    return glyph < 0 ? GLYPH_UNKNOWN : (uint8_t)glyph;
}

/* Drawing on the framebuffer the bootloader set up (a 32-bit mode with the
 * BIOS 8x16 font). Colors are 0x00RRGGBB, coordinates are pixels. The text
 * terminal (fb.c) is built on this; a window system would be too. */
int  gfx_init(void);                    /* 1 if there is a graphics mode; clears the screen */
const uint8_t* gfx_font(void);          /* 256 glyphs of 16 bytes */
int  gfx_width(void);
int  gfx_height(void);
void gfx_fill_rect(int x, int y, int w, int h, uint32_t rgb);   /* clipped to the screen */
void gfx_draw_char(int x, int y, unsigned char glyph, uint32_t fg, uint32_t bg);
void gfx_draw_string(int x, int y, const char* s, uint32_t fg, uint32_t bg);
/* Copies w*h pixels (0x00RRGGBB, row after row) to (x, y), clipped. */
void gfx_blit(int x, int y, int w, int h, const uint32_t* pixels);

/* The mouse pointer: drawn over everything, moved by the mouse driver. */
void gfx_cursor_move(int x, int y);

/* Programs draw over the terminal; the shell repaints it after they end. */
void gfx_mark_dirty(void);
int  gfx_take_dirty(void);              /* 1 once after something drew */

#endif
