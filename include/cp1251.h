#ifndef CP1251_H
#define CP1251_H

/* The Windows code page 1251, one byte per character: what Bulgarian text files and web pages were written in before
 * UTF-8 (utf8.h), and the order of the letters in the fonts. */

#include "utf8.h"

static inline uint16_t cp1251_to_unicode(unsigned char c) {
    static const uint16_t middle[64] = {
        0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
        0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
        0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
        0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
        0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
        0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
        0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    };
    return c < 0x80 ? c : c >= 0xC0 ? (uint16_t)(0x410 + c - 0xC0) : middle[c - 0x80];
}

/* -1: the page does not have it. */
static inline int cp1251_from_unicode(uint32_t u) {
    if (u < 0x80) return (int)u;
    if (u >= 0x410 && u < 0x450) return (int)(u - 0x410 + 0xC0);
    for (int c = 0x80; c < 0xC0; c++) if (cp1251_to_unicode((unsigned char)c) == u) return c;
    return -1;
}

/* n bytes of this page as UTF-8. Its length, at most three times as much; out 0: only that. */
static inline int cp1251_to_utf8(const char* s, int n, char* out) {
    int len = 0;
    char b[UTF8_MAX];
    for (int i = 0; i < n; i++) {
        int k = utf8_put(cp1251_to_unicode((unsigned char)s[i]), b);
        for (int j = 0; j < k; j++, len++) if (out) out[len] = b[j];
    }
    return len;
}

/* The other way: the length, or -1 if there is something that the page does not have. out may be s, or 0: only looking. */
static inline int cp1251_from_utf8(const char* s, int n, char* out) {
    int len = 0;
    uint32_t u;
    for (int i = 0; i < n; len++) {
        i += utf8_next(s + i, n - i, &u);
        int c = cp1251_from_unicode(u);
        if (c < 0) return -1;
        if (out) out[len] = (char)c;
    }
    return len;
}

/* The text of a file as UTF-8, in place. What is not UTF-8 is taken for this page, and *old is 1 then. Without the mark that
 * some editors put in front. The length, or -1 with s as it was: it would be more than max. */
static inline int text_from_file(char* s, int n, int max, int* old) {
    *old = !utf8_ok(s, n);
    if (!*old) {
        int mark = n >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF ? 3 : 0;
        for (int i = mark; mark && i < n; i++) s[i - 3] = s[i];
        return n - mark;
    }
    int size = cp1251_to_utf8(s, n, 0);
    if (size > max) return -1;
    for (int from = n, to = size; from--; ) {       /* from the end: nothing is written over before it is read */
        char b[UTF8_MAX];
        int k = utf8_put(cp1251_to_unicode((unsigned char)s[from]), b);
        to -= k;
        for (int j = 0; j < k; j++) s[to + j] = b[j];
    }
    return size;
}

#endif
