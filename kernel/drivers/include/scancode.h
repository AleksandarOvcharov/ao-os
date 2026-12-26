#ifndef SCANCODE_H
#define SCANCODE_H

#include <stdint.h>

/* Translate PS/2 scancode to a character or special key code (keyboard.h).
 * Handles shift, ctrl, and extended key state internally. */
int translate_scancode(unsigned char scancode);

#endif
