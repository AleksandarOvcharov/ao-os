#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

#define KEY_UP      0x80
#define KEY_DOWN    0x81
#define KEY_LEFT    0x82
#define KEY_RIGHT   0x83
#define KEY_PAGEUP  0x84
#define KEY_PAGEDOWN 0x85
#define KEY_ALT_TAB  0x86
#define KEY_ALT_F4   0x87
#define KEY_ALT_SHIFT 0x88
#define KEY_HOME     0x89
#define KEY_END      0x8A
#define KEY_DELETE   0x8B
#define KEY_PRINT    0x8C
#define KEY_WIN      0x8D    /* the Windows key, pressed and let go alone */
#define KEY_WIN_D    0x8E
#define KEY_WIN_L    0x8F
#define KEY_SHIFT    0x10    /* added to KEY_UP...KEY_END while Shift is held; only the desktop's programs see it */

/* Without the desktop, or for its terminal, Shift changes nothing about an arrow. */
static inline unsigned char keyboard_plain(unsigned char ch) {
    return ch >= KEY_UP + KEY_SHIFT && ch <= KEY_END + KEY_SHIFT ? ch - KEY_SHIFT : ch;
}

void keyboard_init(void);
void keyboard_irq_handler(void);
unsigned char keyboard_getchar(void);       /* the next key for the terminal, or 0 */

/* For the desktop: after keyboard_redirect(1) it takes every key with
 * keyboard_take() and passes the terminal's on with keyboard_give(). */
void keyboard_redirect(int on);
unsigned char keyboard_take(void);
void keyboard_give(unsigned char ch);

#endif
