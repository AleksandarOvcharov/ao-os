#ifndef VGA_H
#define VGA_H

#include <stdint.h>
#include <stddef.h>

enum vga_color {
    VGA_COLOR_BLACK = 0,
    VGA_COLOR_BLUE = 1,
    VGA_COLOR_GREEN = 2,
    VGA_COLOR_CYAN = 3,
    VGA_COLOR_RED = 4,
    VGA_COLOR_MAGENTA = 5,
    VGA_COLOR_BROWN = 6,
    VGA_COLOR_LIGHT_GREY = 7,
    VGA_COLOR_DARK_GREY = 8,
    VGA_COLOR_LIGHT_BLUE = 9,
    VGA_COLOR_LIGHT_GREEN = 10,
    VGA_COLOR_LIGHT_CYAN = 11,
    VGA_COLOR_LIGHT_RED = 12,
    VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_LIGHT_BROWN = 14,
    VGA_COLOR_WHITE = 15,
};

/* The screen is 80x25 in text mode and as many 8x16 cells as the graphics
 * mode holds, less a row for the status bar (128x47 at 1024x768, 240x66 at
 * 1920x1080). The history keeps the widest line. */
#define TERM_MAX_WIDTH 240
#define TERM_MAX_HEIGHT 70
#define TERM_HISTORY 1000

uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg);
/* These work on the calling process's terminal. */
void terminal_initialize(void);
void terminal_setcolor(uint8_t color);
/* Text is UTF-8. Its characters may come in pieces, a byte at a time too. */
void terminal_putchar(char c);
void terminal_write(const char* data, size_t size);
void terminal_writestring(const char* data);
void terminal_clear(void);
void terminal_backspace(void);
void terminal_scroll_up(void);
void terminal_scroll_down(void);
void terminal_set_cursor(int row, int col);
void terminal_move_cursor(int cells);    /* back (negative) or forward in a text that may go over several lines */
void terminal_capture_start(char* buf, uint32_t max);
uint32_t terminal_capture_stop(void);
int terminal_cols(void);
int terminal_rows(void);
/* Draws a cell of a terminal in its window (terminal.h); ch: the glyph (gfx.h). */
typedef void (*terminal_cell_fn)(void* window, int row, int col, unsigned char ch, uint32_t fg, uint32_t bg);
/* A line of the history, after terminal_clear() a row of the screen: this text of len bytes, and spaces. Shown by the next
 * terminal_set_cursor(). */
void terminal_put_line(int line, const char* text, int len, uint8_t color);
/* Writes one cell of the screen now, bypassing the history (the next redraw covers it). */
void terminal_put_cell(int row, int col, uint32_t character, uint8_t color);
void terminal_status_cover(int64_t bottom);     /* the program in front draws down to this row of pixels */
void terminal_status_update(void);   /* redraws the status bar of a graphics mode */
void terminal_cell_at(int x, int y, int* col, int* row);   /* text cell under a pixel (640x400 pixels in text mode) */
void terminal_repaint(void);         /* draws the whole screen again (graphics mode) */

#endif
