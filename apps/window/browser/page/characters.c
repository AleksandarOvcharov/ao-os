#include "reader.h"
#include "cp1251.h"

/* How a character is written with those the screen has. */
const char* spelled(uint32_t u) {
    static char one[UTF8_MAX + 1];
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";     /* from 0xC0 on, without their accents */
    static const struct { uint16_t u; const char* s; } others[] = {
        {0x2018, "'"}, {0x2019, "'"}, {0x201A, "'"}, {0x201C, "\""}, {0x201D, "\""}, {0x201E, "\""}, {0x2026, "..."}, {0x2022, "*"}, {0xB7, "*"},
        {0x25CF, "*"}, {0x2039, "<"}, {0x203A, ">"}, {0x2190, "<-"}, {0x2192, "->"}, {0x2212, "-"}, {0x20AC, "EUR"}, {0xA3, "GBP"}, {0xA9, "(c)"},
        {0xAE, "(R)"}, {0x2122, "(TM)"}, {0x2116, "No."}, {0x401, "Е"}, {0x451, "е"}, {0xB1, "+-"}, {0xAD, ""}, {0x2060, ""}, {0xFEFF, ""},
    };
    int c = cp1251_from_unicode(u);
    if (c >= 0xC0 || c == 0xAB || c == 0xBB || c == 0xB0 || c == 0xA7 || (c > ' ' && c < 0x7F)) { one[utf8_put(u, one)] = '\0'; return one; }
    if (u >= 0xC0 && u <= 0xFF) { one[0] = latin[u - 0xC0]; one[1] = '\0'; return one; }
    if (u <= ' ' || u == 0xA0 || (u >= 0x2000 && u <= 0x200A) || u == 0x202F || u == 0x3000) return " ";
    if (u < 0xA0 || (u >= 0x200B && u <= 0x200F)) return "";
    if (u >= 0x2010 && u <= 0x2015) return "-";
    for (unsigned i = 0; i < sizeof others / sizeof others[0]; i++) if (others[i].u == u) return others[i].s;
    return "\xEF\xBF\xBD";              /* UTF8_BAD */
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

/* Bulgarian sites used the page 1251 before UTF-8, and text in one is hardly ever right in the other. What the page says of
 * itself counts when all of it is ASCII: a form can still send other letters.
 * shortcut: the server's "Content-Type: ...; charset=" is not looked at; when pages in a third encoding have to be read. */
int is_1251(const char* s, int n) {
    static const char name[] = "charset=";
    int good = 0, bad = 0;
    uint32_t u;
    for (int i = 0, k; i < n; i += k) {
        k = utf8_next(s + i, n - i, &u);
        if (u == UTF8_BAD) bad++; else if (u >= 0x80) good++;
    }
    if (good || bad) return bad > good;
    for (int i = 0; i < n && i < 4096; i++) {
        int k = 0;
        while (i + k < n && name[k] && (s[i + k] | 32) == (name[k] | 32)) k++;
        if (name[k]) continue;
        i += k;
        if (i < n && (s[i] == '"' || s[i] == '\'')) i++;
        return (n - i >= 12 && same((slice_t){ s + i, 12 }, "windows-1251")) || (n - i >= 6 && same((slice_t){ s + i, 6 }, "cp1251"));
    }
    return 0;
}

/* One character at s, at most n bytes, in the page's encoding. */
int decode(const char* s, int n, uint32_t* u) {
    unsigned char c = (unsigned char)s[0];
    if (c == '&') { int len = entity(s, n, u); if (len) return len; }
    if (!reader.page->cp1251) return utf8_next(s, n, u);
    *u = cp1251_to_unicode(c);
    return 1;
}

static int percent(int c, char* out) {
    out[0] = '%';
    out[1] = "0123456789ABCDEF"[c >> 4];
    out[2] = "0123456789ABCDEF"[c & 15];
    return 3;
}

int sent_1251(uint32_t u, char* out) {
    int c = cp1251_from_unicode(u);
    if (c >= 0) return percent(c, out);
    ao_strcpy(out, "%26%23");                           /* "&#8364;", as all browsers do */
    ao_itoa((int)u, out + 6);
    ao_strcpy(out + ao_strlen(out), "%3B");
    return (int)ao_strlen(out);
}

/* An address or a value in the page, with its entities written out. The question in an address is in the page's encoding for the server. */
int address(slice_t v, int link, char* out, int max) {
    int n = 0, asks = 0;
    for (int i = 0; i < v.n; ) {
        uint32_t u = 0;
        int len = v.at[i] == '&' ? entity(v.at + i, v.n - i, &u) : 0;
        if (n + 21 > max) return -1;
        if (!len && reader.page->cp1251) { u = cp1251_to_unicode((unsigned char)v.at[i]); len = 1; }
        if (u == '?' || u == '#') asks = u == '?' && link && reader.page->cp1251;
        if (!len) out[n++] = v.at[i];
        else if (asks && u >= 0x80) n += sent_1251(u, out + n);
        else n += utf8_put(u ? u : '?', out + n);
        i += len ? len : 1;
    }
    if (n >= max) return -1;
    out[n] = '\0';
    return n;
}
