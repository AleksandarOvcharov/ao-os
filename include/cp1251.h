#ifndef CP1251_H
#define CP1251_H

/* Text in AO OS has one byte per character, in the Windows code page 1251: ASCII, and the Cyrillic
 * letters from 0xC0 on. Here are its characters, and the way to and from UTF-8, which other systems
 * use for text files. Used by the kernel and, through ao.h, by programs. */

#ifndef AO_H            /* it has the types already */
#include <stdint.h>
#endif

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

/* A character that can be typed and seen. The codes from 0x80 to 0x9F are keys (AO_KEY_UP...). */
static inline int cp1251_is_text(int c) { return (c >= ' ' && c < 0x7F) || (c >= 0xA0 && c <= 0xFF); }

static inline char cp1251_upper(char ch) {
    unsigned char c = (unsigned char)ch;
    return (char)((c >= 'a' && c <= 'z') || c >= 0xE0 ? c - 32 : c);
}

/* The Bulgarian phonetic keyboard: the Latin letter on the key of each small letter from 0xE0 on, and
 * with Shift. \1: not on the keyboard. */
#define CP1251_KEYS       "abwgdevzijklmnoprstufhc`[]y\1x\1\\q"
#define CP1251_KEYS_SHIFT "ABWGDEVZIJKLMNOPRSTUFHC~{}Y\1X\1|Q"

/* The small Latin letter on the key that gave this one, for programs in which letters are commands. */
static inline int cp1251_latin(int key) {
    if (key >= 0xC0 && key <= 0xFF) return CP1251_KEYS[key & 31];
    return key >= 'A' && key <= 'Z' ? key + 32 : key;
}

/* The bytes at the end of s that are the start of an unfinished UTF-8 character. */
static inline int utf8_unfinished(const char* s, int n) {
    for (int back = 1; back <= 3 && back <= n; back++) {
        unsigned char c = (unsigned char)s[n - back];
        if (c >= 0xC0) return back < (c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2) ? back : 0;
        if (c < 0x80) return 0;
    }
    return 0;
}

/* Turns UTF-8 into this page, in place. Returns the new length, or -1 with s as it was: it is not UTF-8
 * or, unless lossy (they become '?'), has characters that the page does not have. */
static inline int utf8_to_cp1251(char* s, int n, int lossy) {
    for (int write = 0; write < 2; write++) {               /* first only looking */
        int len = 0;
        for (int i = 0; i < n; ) {
            unsigned char c = (unsigned char)s[i++];
            int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
            if (more < 0 || i + more > n) return -1;
            uint32_t u = more ? c & (0x3Fu >> more) : c;
            for (int k = 0; k < more; k++, i++) {
                if (((unsigned char)s[i] & 0xC0) != 0x80) return -1;
                u = u << 6 | ((unsigned char)s[i] & 0x3F);
            }
            if (u == 0xFEFF && i == 3) continue;            /* the mark some editors put in front */
            int to = cp1251_from_unicode(u);
            if (to < 0 && !lossy) return -1;
            if (write) s[len] = (char)(to < 0 ? '?' : to);
            len++;
        }
        if (write) return len;
    }
    return -1;
}

/* The other way; out 0: only the length. */
static inline int cp1251_to_utf8(const char* s, int n, char* out) {
    int len = 0;
    for (int i = 0; i < n; i++) {
        uint16_t u = cp1251_to_unicode((unsigned char)s[i]);
        char b[3];
        int k = 0;
        if (u < 0x80) b[k++] = (char)u;
        else if (u < 0x800) { b[k++] = (char)(0xC0 | u >> 6); b[k++] = (char)(0x80 | (u & 0x3F)); }
        else { b[k++] = (char)(0xE0 | u >> 12); b[k++] = (char)(0x80 | (u >> 6 & 0x3F)); b[k++] = (char)(0x80 | (u & 0x3F)); }
        for (int j = 0; j < k; j++, len++) if (out) out[len] = b[j];
    }
    return len;
}

#endif
