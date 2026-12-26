#ifndef AO_CONSOLE_H
#define AO_CONSOLE_H

/* The terminal: text, colors and keys */

#include "ao/base.h"

/* ao_getchar() and ao_getkey() give a key as a number: the character it types (its code point: '\n', 'a', 0x43F; utf8_put()
 * makes text of it), or one of these. A pipe gives ao_getchar() a byte at a time. */
#define AO_KEY_UP       0x80
#define AO_KEY_DOWN     0x81
#define AO_KEY_LEFT     0x82
#define AO_KEY_RIGHT    0x83
#define AO_KEY_PAGEUP   0x84
#define AO_KEY_PAGEDOWN 0x85
#define AO_KEY_HOME     0x89
#define AO_KEY_END      0x8A
#define AO_KEY_DELETE   0x8B
#define AO_KEY_SHIFT    0x10    /* added to these while Shift is down, in a window on the desktop */

// Colors
enum vga_color {
    COLOR_BLACK = 0,
    COLOR_BLUE = 1,
    COLOR_GREEN = 2,
    COLOR_CYAN = 3,
    COLOR_RED = 4,
    COLOR_MAGENTA = 5,
    COLOR_BROWN = 6,
    COLOR_LIGHT_GREY = 7,
    COLOR_DARK_GREY = 8,
    COLOR_LIGHT_BLUE = 9,
    COLOR_LIGHT_GREEN = 10,
    COLOR_LIGHT_CYAN = 11,
    COLOR_LIGHT_RED = 12,
    COLOR_LIGHT_MAGENTA = 13,
    COLOR_YELLOW = 14,
    COLOR_WHITE = 15,
};

// Console
static inline void ao_print(const char* str) {
    syscall(SYS_PRINT, (uintptr_t)str, 0, 0);
}

static inline void ao_putchar(char c) {
    syscall(SYS_PUTCHAR, (uint64_t)c, 0, 0);
}

static inline void ao_clear(void) {
    syscall(SYS_CLEAR, 0, 0, 0);
}

static inline void ao_println(const char* str) {
    ao_print(str);
    ao_putchar('\n');
}

static inline void ao_setcolor(enum vga_color fg, enum vga_color bg) {
    syscall(SYS_SETCOLOR, (uint64_t)((int)fg | ((int)bg << 4)), 0, 0);
}

// Keyboard
static inline int ao_getchar(void) {
    return syscall(SYS_GETCHAR, 0, 0, 0);
}

static inline int ao_readline(char* buf, uint32_t maxlen) {
    return syscall(SYS_READLINE, (uintptr_t)buf, maxlen, 0);
}

static inline int ao_write(const char* buf, uint32_t len) {
    return syscall(SYS_WRITE, (uintptr_t)buf, len, 0);
}

// Keyboard without waiting: the next key, or 0 if none has been pressed.
static inline int ao_getkey(void) {
    return syscall(SYS_GETKEY, 0, 0, 0);
}

/* The text screen: its size, and one character at a place. color: foreground | background << 4
 * (the VGA colors). Cells stay until something is printed over them. */
static inline void ao_term_size(int* cols, int* rows) {
    int v = syscall(SYS_TERM_SIZE, 0, 0, 0);
    *cols = v >> 16;
    *rows = v & 0xFFFF;
}

static inline void ao_put_cell(int row, int col, uint32_t character, uint8_t color) {
    syscall(SYS_PUT_CELL, (uint64_t)row, (uint64_t)col, (character & 0xFF) | (uint32_t)color << 8 | character >> 8 << 16);
}

#endif
