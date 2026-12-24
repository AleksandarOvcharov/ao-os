#ifndef STDLIB_H
#define STDLIB_H

#include <stddef.h>

/* Any thread may call these. */
void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void* realloc(void* old, size_t size);
void free(void* p);

__attribute__((noreturn)) void exit(int code);
int atoi(const char* s);

#endif
