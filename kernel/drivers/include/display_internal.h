#ifndef DISPLAY_INTERNAL_H
#define DISPLAY_INTERNAL_H

#include "vga.h"
#include <stdint.h>
#include <stddef.h>

/* Shared terminal state — used by vga.c, fb.c and terminal.c */
extern char term_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
extern uint8_t term_color_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
extern int term_cols;
extern int term_rows;
extern int scroll_offset;
extern int current_line;
extern size_t terminal_column;
extern uint8_t terminal_color;
extern uint16_t* vga_memory;
extern int cursor_visible;
extern int rendering_enabled;

extern const uint8_t letters_font[128][16];          /* from 0x80 on, made by tools/termfont.py */

/* VGA text mode (vga.c) */
uint16_t vga_entry(unsigned char uc, uint8_t color);

/* Framebuffer of a graphics mode (fb.c) */
extern int fb_active;
int fb_init(void);                                   /* 1 if the bootloader set a graphics mode */
void fb_cell(int row, int col, uint16_t entry);      /* draws a cell if it changed */
void fb_cell_at(int x, int y, int* col, int* row);   /* the cell under a pixel; text mode: 8x16 pixels each */

#endif
