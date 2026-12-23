#ifndef DISPLAY_INTERNAL_H
#define DISPLAY_INTERNAL_H

#include "terminal.h"
#include <stdint.h>
#include <stddef.h>

/* vga.c */
extern uint16_t* vga_memory;
uint16_t vga_entry(unsigned char uc, uint8_t color);
int first_visible_line(const terminal_t* t);    /* the line of the history in the top row */
void render(terminal_t* t);
void show_cursor(terminal_t* t);                /* after it moved */
void cursor_shape(void);

/* Framebuffer of a graphics mode (fb.c) */
extern int fb_active;
int fb_init(terminal_t* t);                          /* 1 if the bootloader set a graphics mode */
void fb_cell(terminal_t* t, int row, int col, uint16_t entry);      /* draws a cell if it changed */
void fb_cell_at(int x, int y, int* col, int* row);   /* the cell under a pixel; text mode: 8x16 pixels each */
void show_nothing(terminal_t* t);                    /* the next render draws every cell */

/* cyrillic.c */
void add_cyrillic(uint8_t font[256 * 16]);

/* select.c */
#define SELECTED_COLOR 0x70                     /* black on light grey */
int terminal_is_selected(const terminal_t* t, int line, int col);

#endif
