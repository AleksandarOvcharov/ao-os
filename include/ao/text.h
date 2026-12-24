#ifndef AO_TEXT_H
#define AO_TEXT_H

/* Small helpers for strings and numbers */

#include "ao/console.h"

// String length
static inline size_t ao_strlen(const char* str) {
    size_t len = 0;
    while (str[len]) len++;
    return len;
}

// String copy
static inline void ao_strcpy(char* dest, const char* src) {
    while (*src) {
        *dest++ = *src++;
    }
    *dest = '\0';
}

// String compare
static inline int ao_strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(unsigned char*)s1 - *(unsigned char*)s2;
}

// Memory set
static inline void ao_memset(void* ptr, int value, size_t num) {
    unsigned char* p = (unsigned char*)ptr;
    while (num--) {
        *p++ = (unsigned char)value;
    }
}

// Memory copy
static inline void ao_memcpy(void* dest, const void* src, size_t num) {
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    while (num--) {
        *d++ = *s++;
    }
}

// Integer to string
static inline void ao_itoa(int value, char* str) {
    int i = 0;
    int is_negative = 0;

    if (value < 0) {
        is_negative = 1;
        value = -value;
    }

    if (value == 0) {
        str[i++] = '0';
    } else {
        char temp[12];
        int j = 0;
        while (value > 0) {
            temp[j++] = '0' + (value % 10);
            value /= 10;
        }
        if (is_negative) {
            str[i++] = '-';
        }
        while (j > 0) {
            str[i++] = temp[--j];
        }
    }
    str[i] = '\0';
}

// Print integer
static inline void ao_printint(int value) {
    char buffer[12];
    ao_itoa(value, buffer);
    ao_print(buffer);
}

// Delay (busy wait)
static inline void ao_delay(uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        __asm__ volatile("nop");
    }
}

#endif
