#ifndef CLIPBOARD_H
#define CLIPBOARD_H

#include <stdint.h>

#define CLIPBOARD_MAX (256 * 1024)

/* The text that was copied last, for every program and the terminal. It stays when the program ends. */
int clipboard_set(const char* text, uint32_t len);     /* 0, or -1 (too long, not text, no memory): then it is as it was */
/* Copies at most max bytes from place at on. Returns how many. */
uint32_t clipboard_get(uint32_t at, char* out, uint32_t max);
uint32_t clipboard_size(void);

#endif
