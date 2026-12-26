#ifndef TERMINAL_H
#define TERMINAL_H

#include <stdint.h>
#include "shell.h"
#include "vga.h"

#define TERMINAL_KEYS 256

/* One terminal: its text, the keys that wait for it, its shell and the program in front. The first is
 * the whole screen; on the desktop it is a window, and there can be more. Every process belongs to
 * one (process_t.term), and what the kernel prints or reads for a process goes there. */
typedef struct terminal {
    /* kernel/drivers/display/. A program can be in here when the terminal is closed, so what
     * programs may call works with interrupts off. */
    int line, column;               /* the cursor: a line of the history */
    int cols, rows;
    int scroll_offset;
    int lines_below;                /* of a text that the cursor went back into: they stay on the screen */
    int stride;                     /* the width of a line in the three below */
    uint16_t* text;                 /* TERM_HISTORY lines of characters. shortcut: one above U+FFFF is kept as UTF8_BAD, when the font has some */
    uint8_t* colors;
    uint16_t* shown;                /* what is on the screen now, rows lines */
    uint8_t color;
    char part[4];                   /* the start of a character whose other bytes were not written yet */
    int part_len;
    int select_from, select_to;     /* line * (stride + 1) + column */
    char* capture;                  /* what is written goes here instead, if set */
    uint32_t capture_len, capture_max;
    terminal_cell_fn cell;          /* draws a cell in the window; 0: on the screen */
    void* window;

    /* kernel/drivers/input/keyboard.c */
    int keys[TERMINAL_KEYS];
    volatile int key_head, key_tail;
    char rest[4];                   /* of a character that a read had no room for: the next one gets it */
    int rest_len;

    uint64_t foreground;            /* the program that has the keyboard; 0: the shell */
    shell_t shell;
} terminal_t;

terminal_t* terminal_first(void);
terminal_t* terminal_current(void);             /* the calling process's */
terminal_t* terminal_new(int cols, int rows, terminal_cell_fn fn, void* window);    /* or 0 */
void terminal_free(terminal_t* t);              /* nobody may use it any more */
/* Moves the first terminal, made cols*rows big, into a window; fn 0 brings it back. */
void terminal_to_window(terminal_cell_fn fn, void* window, int cols, int rows);

/* Selects from the cell edge where it started to this one. */
void terminal_select(terminal_t* t, int col, int row, int start);
void terminal_select_none(terminal_t* t);
uint32_t terminal_selected_max(const terminal_t* t);                    /* room for the selected text; 0: there is none */
uint32_t terminal_selected(const terminal_t* t, char* out, uint32_t max);     /* as UTF-8; returns its length */

#endif
