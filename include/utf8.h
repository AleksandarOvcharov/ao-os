#ifndef UTF8_H
#define UTF8_H

/* Text in AO OS is UTF-8: names, commands, what programs print and draw. This is the only decoder and encoder;
 * the kernel, the host tests and, through ao.h, programs use it. A character is a code point, and takes one place on
 * the screen. What is not UTF-8 reads as UTF8_BAD, never past the end of the text.
 * shortcut: wide (Chinese) and combining characters take one place too, when there is a font that has them. */

#ifndef AO_H            /* it has the types already */
#include <stdint.h>
#endif

#define UTF8_BAD 0xFFFDu        /* the replacement sign */
#define UTF8_MAX 4              /* bytes of a character */

/* How many bytes follow this one in its character; -1: none starts with it. */
static inline int utf8_more(char first) {
    unsigned char c = (unsigned char)first;
    return c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
}

/* The character at s, which has n > 0 bytes: its length. Text with a 0 at its end may give UTF8_MAX as n.
 * Damaged: UTF8_BAD, and as many bytes as could have been the start of a character, at least 1. */
static inline int utf8_next(const char* s, int n, uint32_t* u) {
    const unsigned char* p = (const unsigned char*)s;
    int more = utf8_more(*s), i = 1;
    uint32_t v = more > 0 ? p[0] & (0x3Fu >> more) : p[0];
    for (; i <= more && i < n; i++) {               /* the second byte says whether it is too long, a surrogate or too high */
        unsigned low = i > 1 ? 0x80 : p[0] == 0xE0 ? 0xA0 : p[0] == 0xF0 ? 0x90 : 0x80;
        unsigned high = i > 1 ? 0xBF : p[0] == 0xED ? 0x9F : p[0] == 0xF4 ? 0x8F : 0xBF;
        if (p[i] < low || p[i] > high) break;
        v = v << 6 | (p[i] & 0x3Fu);
    }
    *u = more < 0 || i <= more ? UTF8_BAD : v;
    return i;
}

/* Writes a character, or UTF8_BAD for a number that is none. Its length, at most UTF8_MAX. */
static inline int utf8_put(uint32_t u, char* out) {
    if (u > 0x10FFFF || (u >= 0xD800 && u < 0xE000)) u = UTF8_BAD;
    if (u < 0x80) { out[0] = (char)u; return 1; }
    int more = u < 0x800 ? 1 : u < 0x10000 ? 2 : 3;
    for (int i = more; i > 0; i--, u >>= 6) out[i] = (char)(0x80 | (u & 0x3F));
    out[0] = (char)((0xFF00 >> (more + 1) & 0xFF) | u);
    return more + 1;
}

/* The bytes at the end of s that are the start of an unfinished character. */
static inline int utf8_unfinished(const char* s, int n) {
    uint32_t u;
    for (int back = 1; back <= 3 && back <= n; back++) {
        const char* p = s + n - back;
        if (((unsigned char)*p & 0xC0) != 0x80) return utf8_more(*p) >= back && utf8_next(p, back, &u) == back ? back : 0;
    }
    return 0;
}

/* 1 if all of it is UTF-8. */
static inline int utf8_ok(const char* s, int n) {
    uint32_t u;
    for (int i = 0, k; i < n; i += k) {
        k = utf8_next(s + i, n - i, &u);
        if (u == UTF8_BAD && !(k == 3 && (unsigned char)s[i] == 0xEF)) return 0;        /* the sign itself is a character */
    }
    return 1;
}

/* A character that can be typed and seen: no control character. Those from 0x80 to 0x9F are numbers of keys (AO_KEY_UP...). */
static inline int utf8_is_text(uint32_t u) {
    return u >= ' ' && !(u >= 0x7F && u < 0xA0) && !(u >= 0xD800 && u < 0xE000) && u <= 0x10FFFF;
}

/* A name for a file: UTF-8, nothing that cannot be seen and no '/'. So two names that look alike are not one with damaged bytes. */
static inline int utf8_is_name(const char* s) {
    uint32_t u;
    const char* p = s;
    while (*p) {
        p += utf8_next(p, UTF8_MAX, &u);
        if (!utf8_is_text(u) || u == '/') return 0;
    }
    return p > s && utf8_ok(s, (int)(p - s));
}

/* ── Places in a text ───────────────────────────────────────────────────── */

/* How many characters n bytes have, which is how many places they take on the screen. */
static inline int utf8_count(const char* s, int n) {
    uint32_t u;
    int count = 0;
    for (int i = 0; i < n; i += utf8_next(s + i, n - i, &u)) count++;
    return count;
}

/* The bytes of the first count characters, or n if there are not that many. */
static inline int utf8_bytes(const char* s, int n, int count) {
    uint32_t u;
    int i = 0;
    while (i < n && count-- > 0) i += utf8_next(s + i, n - i, &u);
    return i;
}

/* The most bytes, up to max, after which text that ends with a 0 can be cut. */
static inline int utf8_cut(const char* s, int max) {
    int n = 0;
    while (n < max && s[n]) n++;
    return s[n] && ((unsigned char)s[n] & 0xC0) == 0x80 ? n - utf8_unfinished(s, n) : n;
}

/* The length of the character that ends before s[at], at > 0. */
static inline int utf8_before(const char* s, int at) {
    uint32_t u;
    for (int k = UTF8_MAX; k > 1; k--) if (k <= at && utf8_next(s + at - k, k, &u) == k) return k;
    return 1;
}

/* ── Capital and small letters ──────────────────────────────────────────── */

/* The capital letter, which has as many bytes.
 * shortcut: Latin without the letters of Latin Extended, and Cyrillic; when names in other alphabets have to match in any case. */
static inline uint32_t utf8_upper(uint32_t u) {
    if ((u >= 'a' && u <= 'z') || (u >= 0xE0 && u < 0xFF && u != 0xF7) || (u >= 0x430 && u < 0x450)) return u - 32;
    if (u >= 0x450 && u < 0x460) return u - 80;
    if ((u >= 0x460 && u < 0x482) || (u >= 0x48A && u < 0x4C0) || (u >= 0x4D0 && u < 0x530)) return u & ~1u;
    return u;
}

/* The bytes at the start of two texts that are the same characters, in any case. */
static inline int utf8_alike(const char* a, const char* b) {
    int i = 0;
    while (a[i] && b[i]) {
        uint32_t u, v;
        int k = utf8_next(a + i, UTF8_MAX, &u), same = utf8_next(b + i, UTF8_MAX, &v) == k && utf8_upper(u) == utf8_upper(v);
        for (int j = 0; u == UTF8_BAD && same && j < k; j++) same = a[i + j] == b[i + j];     /* what is damaged is not all the same */
        if (!same) break;
        i += k;
    }
    return i;
}

static inline int utf8_same(const char* a, const char* b) {
    int n = utf8_alike(a, b);
    return !a[n] && !b[n];
}

/* ── The Bulgarian phonetic keyboard ────────────────────────────────────── */

/* The Latin letter on the key of each small letter from U+0430 on, and with Shift. \1: not on the keyboard. */
#define CYRILLIC_KEYS       "abwgdevzijklmnoprstufhc`[]y\1x\1\\q"
#define CYRILLIC_KEYS_SHIFT "ABWGDEVZIJKLMNOPRSTUFHC~{}Y\1X\1|Q"

/* The small Latin letter on the key that gave this one, for programs in which letters are commands. */
static inline int key_latin(int key) {
    if (key >= 0x410 && key < 0x450) return CYRILLIC_KEYS[(key - 0x410) & 31];
    return key >= 'A' && key <= 'Z' ? key + 32 : key;
}

#endif
