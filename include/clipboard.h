#ifndef CLIPBOARD_H
#define CLIPBOARD_H

#include <stdint.h>

/* One text for all programs, in the letters of letters.h */
#define CLIPBOARD_MAX 65536

int clipboard_set(const char* text, uint32_t len);      /* 0, or -1: too long */
int clipboard_get(char* out, uint32_t max);             /* how many bytes; no '\0' at the end */

#endif
