#ifndef STDIO_H
#define STDIO_H

#include <stdarg.h>
#include <stddef.h>

/* %d %i %u %x %X %p %c %s %%, with - 0 a width, a precision for %s, and h, l, ll or z. No floating point: programs have no
 * SSE. The result is the length of all of the text, also when it did not fit. */
int printf(const char* format, ...) __attribute__((format(printf, 1, 2)));
int dprintf(int handle, const char* format, ...) __attribute__((format(printf, 2, 3)));     /* 2: errors */
int snprintf(char* out, size_t size, const char* format, ...) __attribute__((format(printf, 3, 4)));
int vsnprintf(char* out, size_t size, const char* format, va_list args);
int puts(const char* s);
int putchar(int c);

#endif
