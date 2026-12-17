#ifndef GFX_H
#define GFX_H

#include <stdint.h>

/* Drawing on the framebuffer the bootloader set up (a 32-bit mode with the
 * BIOS 8x16 font). Colors are 0x00RRGGBB, coordinates are pixels. The text
 * terminal (fb.c) is built on this; a window system would be too. */
int  gfx_init(void);                    /* 1 if there is a graphics mode; clears the screen */
int  gfx_width(void);
int  gfx_height(void);
void gfx_fill_rect(int x, int y, int w, int h, uint32_t rgb);   /* clipped to the screen */
void gfx_draw_char(int x, int y, unsigned char c, uint32_t fg, uint32_t bg);
void gfx_draw_string(int x, int y, const char* s, uint32_t fg, uint32_t bg);

#endif
