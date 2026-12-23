#ifndef STRING_H
#define STRING_H

#include <stddef.h>

size_t strlen(const char* str);
int strcmp(const char* s1, const char* s2);
int strncmp(const char* s1, const char* s2, size_t n);
char* strcpy(char* dest, const char* src);
/* The next word of a command line: sets *word to its start and moves *s past it. A word is what stands
 * between spaces, or between double quotes. Returns its length, or -1 at the end of the line. */
int next_word(const char** s, const char** word);
char* strncpy(char* dest, const char* src, size_t n);
char* strcat(char* dest, const char* src);
void* memset(void* ptr, int value, size_t num);
void* memcpy(void* dest, const void* src, size_t n);

int memcmp(const void* a, const void* b, size_t n);

#endif
