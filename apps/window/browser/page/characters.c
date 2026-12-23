#include "reader.h"

/* How a character is written with those the screen has. */
const char* spelled(uint32_t u) {
    static char one[2];
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";     /* from 0xC0 on, without their accents */
    static const struct { uint16_t u; const char* s; } others[] = {
        {0x2018, "'"}, {0x2019, "'"}, {0x201A, "'"}, {0x201C, "\""}, {0x201D, "\""}, {0x201E, "\""}, {0x2026, "..."}, {0x2022, "*"}, {0xB7, "*"},
        {0x25CF, "*"}, {0x2039, "<"}, {0x203A, ">"}, {0x2190, "<-"}, {0x2192, "->"}, {0x2212, "-"}, {0x20AC, "EUR"}, {0xA3, "GBP"}, {0xA9, "(c)"},
        {0xAE, "(R)"}, {0x2122, "(TM)"}, {0x2116, "No."}, {0x401, "\xC5"}, {0x451, "\xE5"}, {0xB1, "+-"}, {0xAD, ""}, {0x2060, ""}, {0xFEFF, ""},
    };
    int c = cp1251_from_unicode(u);
    if (c >= 0xC0 || c == 0xAB || c == 0xBB || c == 0xB0 || c == 0xA7 || (c > ' ' && c < 0x7F)) { one[0] = (char)c; return one; }
    if (u >= 0xC0 && u <= 0xFF) { one[0] = latin[u - 0xC0]; return one; }
    if (u <= ' ' || u == 0xA0 || (u >= 0x2000 && u <= 0x200A) || u == 0x202F || u == 0x3000) return " ";
    if (u < 0xA0 || (u >= 0x200B && u <= 0x200F)) return "";
    if (u >= 0x2010 && u <= 0x2015) return "-";
    for (unsigned i = 0; i < sizeof others / sizeof others[0]; i++) if (others[i].u == u) return others[i].s;
    return "?";
}

int same(slice_t s, const char* word) {
    int i = 0;
    for (; i < s.n && word[i]; i++) if ((s.at[i] >= 'A' && s.at[i] <= 'Z' ? s.at[i] + 32 : s.at[i]) != word[i]) return 0;
    return i == s.n && !word[i];
}

/* "&amp;" and the like at s: how long it is and what it means, or 0. */
static int entity(const char* s, int n, uint32_t* u) {
    static const struct { const char* name; uint16_t u; } names[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"copy", 0xA9}, {"reg", 0xAE}, {"trade", 0x2122},
        {"laquo", 0xAB}, {"raquo", 0xBB}, {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"bull", 0x2022}, {"middot", 0xB7},
        {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bdquo", 0x201E}, {"deg", 0xB0}, {"sect", 0xA7},
        {"euro", 0x20AC}, {"pound", 0xA3}, {"times", 0xD7}, {"larr", 0x2190}, {"rarr", 0x2192}, {"shy", 0xAD}, {"minus", 0x2212},
        {"eacute", 0xE9}, {"egrave", 0xE8}, {"agrave", 0xE0}, {"ccedil", 0xE7}, {"auml", 0xE4}, {"ouml", 0xF6}, {"uuml", 0xFC}, {"szlig", 0xDF},
    };
    int i = 1;
    if (n > 2 && s[1] == '#') {
        int hex = (s[2] | 32) == 'x', first = i = hex ? 3 : 2;
        uint32_t v = 0;
        for (; i < n; i++) {
            int d = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : hex && (s[i] | 32) >= 'a' && (s[i] | 32) <= 'f' ? (s[i] | 32) - 'a' + 10 : -1;
            if (d < 0) break;
            if (v < 0x110000) v = v * (hex ? 16 : 10) + (uint32_t)d;
        }
        if (i == first) return 0;
        *u = v < 0x110000 ? v : '?';
        return i < n && s[i] == ';' ? i + 1 : i;
    }
    while (i < n && i < 10 && ((s[i] | 32) >= 'a' && (s[i] | 32) <= 'z')) i++;
    if (i == n || s[i] != ';') return 0;
    for (unsigned k = 0; k < sizeof names / sizeof names[0]; k++) if (same((slice_t){ s + 1, i - 1 }, names[k].name)) { *u = names[k].u; return i + 1; }
    return 0;
}

/* One character at s, at most n bytes: UTF-8 or, where it is not, the page 1251 that Bulgarian sites used before it. */
int decode(const char* s, int n, uint32_t* u) {
    unsigned char c = (unsigned char)s[0];
    if (c == '&') { int len = entity(s, n, u); if (len) return len; }
    int more = c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 0;
    uint32_t v = c & (0x3Fu >> more);
    int i = 1;
    while (i <= more && i < n && ((unsigned char)s[i] & 0xC0) == 0x80) v = v << 6 | ((unsigned char)s[i++] & 0x3F);
    if (more && i > more) { *u = v; return i; }
    *u = cp1251_to_unicode(c);
    return 1;
}

/* An address or a value in the page, with its entities written out. */
int address(slice_t v, char* out, int max) {
    int n = 0;
    for (int i = 0; i < v.n; ) {
        uint32_t u = 0;
        int len = v.at[i] == '&' ? entity(v.at + i, v.n - i, &u) : 0;
        if (n + 5 > max) return -1;
        if (!len) out[n++] = v.at[i];
        else if (u < 0x80) out[n++] = u ? (char)u : '?';
        else {
            if (u >= 0x10000) { out[n++] = (char)(0xF0 | u >> 18); out[n++] = (char)(0x80 | (u >> 12 & 63)); }
            else if (u >= 0x800) out[n++] = (char)(0xE0 | u >> 12);
            out[n++] = (char)(u >= 0x800 ? 0x80 | (u >> 6 & 63) : 0xC0 | u >> 6);
            out[n++] = (char)(0x80 | (u & 63));
        }
        i += len ? len : 1;
    }
    if (n >= max) return -1;
    out[n] = '\0';
    return n;
}
