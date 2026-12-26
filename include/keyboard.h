#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

/* A key is the character it gives (its code point: Cyrillic is U+0410 and up), or one of these, which no text has. */
#define KEY_UP      0x80
#define KEY_DOWN    0x81
#define KEY_LEFT    0x82
#define KEY_RIGHT   0x83
#define KEY_PAGEUP  0x84
#define KEY_PAGEDOWN 0x85
#define KEY_ALT_TAB  0x86
#define KEY_ALT_F4   0x87
#define KEY_CTRL_ESC 0x88
#define KEY_HOME     0x89
#define KEY_END      0x8A
#define KEY_DELETE   0x8B
#define KEY_PRINT    0x8C
#define KEY_WIN      0x8D    /* the Windows key, pressed and let go alone */
#define KEY_WIN_D    0x8E
#define KEY_WIN_L    0x8F
#define KEY_SHIFT    0x10    /* added to an arrow, a page key, Home, End or Delete while Shift is down; only windows get to see it */

void keyboard_init(void);
void keyboard_scancode(unsigned char scancode);     /* from an interrupt: what a PS/2 keyboard would send */
void ps2_drain(void);
void ps2_poll(void);                        /* for long waits with interrupts off: the controller holds only a few keys */
/* Whether the letters are Bulgarian. Alt+Shift changes it too. */
int keyboard_bulgarian(void);
void keyboard_set_bulgarian(int on);
void keyboard_irq_handler(void);
int keyboard_getchar(void);                 /* the next key for the caller's terminal, or 0 */

/* For the desktop: after keyboard_redirect(1) it takes every key with
 * keyboard_take() and passes a terminal's on with keyboard_give(). */
void keyboard_redirect(int on);
int keyboard_take(void);
struct terminal;
void keyboard_give(struct terminal* t, int key);
int keyboard_given(const struct terminal* t);                  /* 1 while the terminal has not taken all of it */

#endif
