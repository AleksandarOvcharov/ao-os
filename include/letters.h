#ifndef LETTERS_H
#define LETTERS_H

/* The letters AO OS can show, one byte each, for the kernel and for programs. 0x20..0x7E is ASCII,
 * 0x80..0xBF letters with accents and signs, 0xC0..0xFF the Cyrillic alphabet as in windows-1251.
 * Files and web pages have UTF-8. tools/termfont.py reads the table to make the fonts. */

static const unsigned short letters_80[64] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x040D, 0x2018,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x2014, 0x2019, 0x00BF, 0x0401, 0x045D, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x20AC, 0x2116, 0x00A9, 0x00B7, 0x0451, 0x00AE, 0x201E, 0x201C, 0x201D, 0x2013, 0x2026, 0x2022,
};

/* The letter for a Unicode character, or 0 if there is none. */
static inline int letter_of(int code) {
    if (code < 0x80) return code;
    if (code >= 0x410 && code <= 0x44F) return code - 0x410 + 0xC0;
    for (int i = 0; i < 64; i++) if (letters_80[i] == code) return 0x80 + i;
    return 0;
}

static inline int letter_code(unsigned char letter) {
    return letter < 0x80 ? letter : letter < 0xC0 ? letters_80[letter - 0x80] : letter - 0xC0 + 0x410;
}

/* A key that types a letter; the ones from 0x80 to 0xBF are arrows and the like. */
static inline int letter_key(int key) { return (key >= ' ' && key < 127) || key >= 0xC0; }

/* Writes a character below 0x10000 as UTF-8. How many bytes: up to 3. */
static inline int utf8_put(char* out, int code) {
    if (code < 0x80) { out[0] = (char)code; return 1; }
    if (code < 0x800) { out[0] = (char)(0xC0 | code >> 6); out[1] = (char)(0x80 | (code & 63)); return 2; }
    out[0] = (char)(0xE0 | (code >> 12 & 15)); out[1] = (char)(0x80 | (code >> 6 & 63)); out[2] = (char)(0x80 | (code & 63));
    return 3;
}

/* The next character of UTF-8, and *p moved on. -1 for a byte that is wrong there. */
static inline int utf8_get(const char** p, const char* end) {
    int c = (unsigned char)*(*p)++;
    if (c < 0x80) return c;
    int more = c >= 0xF0 && c < 0xF8 ? 3 : (c >= 0xE0 && c < 0xF0 ? 2 : (c >= 0xC2 && c < 0xE0 ? 1 : 0));
    if (!more || end - *p < more) return -1;
    int code = c & (0x3F >> more);
    for (int i = 0; i < more; i++) {
        if (((*p)[i] & 0xC0) != 0x80) return -1;
        code = code << 6 | ((*p)[i] & 0x3F);
    }
    *p += more;
    return code;
}

/* UTF-8 to letters and back, cut to max with the '\0'. What has no letter is a '?'. */
static inline void letters_from_utf8(char* out, int max, const char* s) {
    const char* end = s;
    int n = 0;
    while (*end) end++;
    while (s < end && n < max - 1) {
        int code = utf8_get(&s, end), letter = code > 0 ? letter_of(code) : 0;
        out[n++] = (char)(letter ? letter : '?');
    }
    out[n] = '\0';
}

static inline void letters_to_utf8(char* out, int max, const char* s) {
    int n = 0;
    for (; *s && n + 3 < max; s++) n += utf8_put(out + n, letter_code((unsigned char)*s));
    out[n] = '\0';
}

#endif
