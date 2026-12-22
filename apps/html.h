#ifndef HTML_H
#define HTML_H

/* A web page as rows of text: HTML (or plain text) goes in, pieces of rows, links and form fields
 * come out. Also web addresses. No system calls, so that tools/tests/browser_test.c can run it.
 * Pages come from strangers: everything here has a limit, and what is over it is left out. */

#include <stdint.h>

#define URL_MAX    1024
#define MAX_TITLE  80
#define MAX_FIELDS 64
#define MAX_FORMS  16
#define FIELD_W    24           /* characters of a text field that are seen */

enum { S_HEAD = 1, S_BOLD = 2, S_CODE = 4, S_RULE = 8 };

/* Characters next to each other that look the same. link: -1 none, >= 0 a link, <= -2 field -2 - link */
typedef struct { int row, text; short col, len, link, style; } span_t;
typedef struct { int name, row; } anchor_t;

enum { F_TEXT, F_SUBMIT, F_HIDDEN };
typedef struct { int type, form; char name[64], value[128]; } field_t;
typedef struct { int action, post; } form_t;

/* The program gives the memory; html_layout() fills it. */
typedef struct {
    char* text;       int text_max, text_len;
    span_t* spans;    int span_max, span_count;
    char* strings;    int string_max, string_len;       /* addresses and anchors' names */
    int* links;       int link_max, link_count;         /* offsets in strings */
    anchor_t* anchors; int anchor_max, anchor_count;
    field_t fields[MAX_FIELDS]; int field_count;
    form_t forms[MAX_FORMS];    int form_count;
    char title[MAX_TITLE];
    int rows;
} page_t;

/* ── Text ───────────────────────────────────────────────────────────────── */

static int h_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int h_space(int c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
static int h_len(const char* s) { int n = 0; while (s[n]) n++; return n; }
static int h_same(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

/* s begins with the lower case word, in any case. */
static int h_starts(const char* s, const char* end, const char* word) {
    while (*word) if (s >= end || h_lower((unsigned char)*s++) != *word++) return 0;
    return 1;
}

/* 0, or -1 if it had to be cut. */
static int h_add(char* out, int max, const char* s) {
    int n = h_len(out);
    while (*s && n < max - 1) out[n++] = *s++;
    out[n] = '\0';
    return *s ? -1 : 0;
}

/* U+00A0..U+00FF in the BIOS font */
static const unsigned char h_latin[96] = {
    32, 173, 155, 156, 63, 157, 63, 63, 32, 99, 166, 174, 170, 0, 114, 32,
    248, 241, 253, 51, 32, 230, 63, 250, 32, 49, 167, 175, 172, 171, 51, 168,
    65, 65, 65, 65, 142, 143, 146, 128, 69, 144, 69, 69, 73, 73, 73, 73,
    63, 165, 79, 79, 79, 79, 153, 120, 63, 85, 85, 85, 154, 89, 63, 225,
    133, 160, 131, 97, 132, 134, 145, 135, 138, 130, 136, 137, 141, 161, 140, 139,
    63, 164, 149, 162, 147, 111, 148, 246, 63, 151, 163, 150, 129, 121, 63, 152,
};
/* U+0410..U+044F: the font has no Cyrillic */
static const char* const h_cyrillic[64] = {
    "A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
    "R", "S", "T", "U", "F", "H", "Ts", "Ch", "Sh", "Sht", "A", "Y", "Y", "E", "Yu", "Ya",
    "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
    "r", "s", "t", "u", "f", "h", "ts", "ch", "sh", "sht", "a", "y", "y", "e", "yu", "ya",
};

static const struct { int code; const char* as; } h_marks[] = {
    { 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" }, { 0x2014, "-" }, { 0x2018, "'" }, { 0x2019, "'" }, { 0x201A, "'" },
    { 0x201C, "\"" }, { 0x201D, "\"" }, { 0x201E, "\"" }, { 0x2022, "*" }, { 0x2026, "..." }, { 0x2032, "'" }, { 0x2039, "<" }, { 0x203A, ">" },
    { 0x20AC, "EUR" }, { 0x2116, "No" }, { 0x2122, "(TM)" }, { 0x2190, "<-" }, { 0x2192, "->" }, { 0x2191, "^" }, { 0x2212, "-" }, { 0x00B7, "*" },
    { 0x0401, "Yo" }, { 0x0451, "yo" }, { 0x2009, " " }, { 0x202F, " " }, { 0x2003, " " }, { 0x2002, " " },
    { 0x200B, "" }, { 0x200C, "" }, { 0x200D, "" }, { 0x200E, "" }, { 0x200F, "" }, { 0x2060, "" }, { 0xFEFF, "" }, { 0xFE0F, "" },
};

/* What the font can show for a character; buf has room for 2. */
static const char* h_shown(int c, char* buf) {
    buf[0] = buf[1] = '\0';
    for (unsigned i = 0; i < sizeof h_marks / sizeof h_marks[0]; i++) if (h_marks[i].code == c) return h_marks[i].as;
    if (c >= 0x410 && c <= 0x44F) return h_cyrillic[c - 0x410];
    if (c >= 32 && c < 127) buf[0] = (char)c;
    else if (c >= 0xA0 && c <= 0xFF) buf[0] = (char)h_latin[c - 0xA0];
    else if (c >= 0x7F) buf[0] = '?';
    return buf;
}

/* The next character of UTF-8, or of windows-1251. A wrong byte counts as Latin-1. */
static int h_next(const char** p, const char* end, int cp1251) {
    int c = (unsigned char)*(*p)++;
    if (c < 0x80) return c;
    if (cp1251) return c >= 0xC0 ? 0x410 + c - 0xC0 : (c == 0xA0 ? ' ' : (c == 0xB9 ? 0x2116 : (c >= 0x91 && c <= 0x97 ? "''\"\"*--"[c - 0x91] : '?')));
    int more = c >= 0xF0 && c < 0xF8 ? 3 : (c >= 0xE0 && c < 0xF0 ? 2 : (c >= 0xC0 && c < 0xE0 ? 1 : 0));
    if (!more || end - *p < more) return c;
    int v = c & (0x3F >> more);
    for (int i = 0; i < more; i++) {
        if (((*p)[i] & 0xC0) != 0x80) return c;
        v = v << 6 | ((*p)[i] & 0x3F);
    }
    *p += more;
    return v;
}

static const struct { const char* name; int code; } h_entities[] = {
    { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xA0 }, { "copy", 0xA9 }, { "reg", 0xAE },
    { "laquo", 0xAB }, { "raquo", 0xBB }, { "middot", 0xB7 }, { "times", 0xD7 }, { "deg", 0xB0 }, { "eacute", 0xE9 }, { "egrave", 0xE8 },
    { "agrave", 0xE0 }, { "ouml", 0xF6 }, { "uuml", 0xFC }, { "auml", 0xE4 }, { "szlig", 0xDF }, { "pound", 0xA3 }, { "sect", 0xA7 },
    { "ndash", 0x2013 }, { "mdash", 0x2014 }, { "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "ldquo", 0x201C }, { "rdquo", 0x201D },
    { "bull", 0x2022 }, { "hellip", 0x2026 }, { "euro", 0x20AC }, { "trade", 0x2122 }, { "larr", 0x2190 }, { "rarr", 0x2192 }, { "shy", 0xAD },
};

/* *p is after a '&'. The character and *p moved on, or '&'. */
static int h_entity(const char** p, const char* end) {
    const char* s = *p;
    if (s < end && *s == '#') {
        int hex = s + 1 < end && h_lower(s[1]) == 'x', v = 0, digits = 0;
        for (s += 1 + hex; s < end; s++, digits++) {
            int c = h_lower(*s), d = c >= '0' && c <= '9' ? c - '0' : (hex && c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
            if (d < 0) break;
            if (v < 0x110000) v = v * (hex ? 16 : 10) + d;
        }
        if (!digits) return '&';
        *p = s + (s < end && *s == ';');
        return v ? v : '?';
    }
    for (unsigned i = 0; i < sizeof h_entities / sizeof h_entities[0]; i++) {
        int n = h_len(h_entities[i].name), k = 0;
        while (k < n && s + k < end && s[k] == h_entities[i].name[k]) k++;
        if (k == n && s + n < end && s[n] == ';') { *p = s + n + 1; return h_entities[i].code; }
    }
    return '&';
}

/* ── Addresses ──────────────────────────────────────────────────────────── */

typedef struct { int https, port; char host[128]; const char* path; } url_t;       /* path: inside the address */

/* http and https only. 0 or -1. */
static int url_parse(const char* url, url_t* out) {
    const char* end = url + h_len(url);
    out->https = h_starts(url, end, "https://");
    if (!out->https && !h_starts(url, end, "http://")) return -1;
    url += out->https ? 8 : 7;
    int n = 0;
    while (*url && *url != '/' && *url != ':' && *url != '?' && *url != '#') {
        if (n >= 127 || (unsigned char)*url <= ' ' || *url == '@') return -1;
        out->host[n++] = (char)h_lower(*url++);
    }
    out->host[n] = '\0';
    out->port = out->https ? 443 : 80;
    if (*url == ':') {
        out->port = 0;
        for (url++; *url >= '0' && *url <= '9'; url++) if ((out->port = out->port * 10 + *url - '0') > 65535) return -1;
    }
    if (*url && *url != '/' && *url != '?' && *url != '#') return -1;
    out->path = url;
    return n && out->port ? 0 : -1;
}

/* Removes "/./" and "/../" from the path that begins at path. */
static void url_clean(char* path) {
    char* out = path;
    char* p = path;
    while (*p && *p != '?' && *p != '#') {
        int dots = p[0] == '/' && p[1] == '.' ? (p[2] == '.' ? 2 : 1) : 0;
        char after = dots ? p[1 + dots] : 'x';
        if (dots && (after == '/' || !after || after == '?' || after == '#')) {
            if (dots == 2) while (out > path && *--out != '/') { }
            p += 1 + dots;
            if (*p != '/') *out++ = '/';
        } else {
            do *out++ = *p++; while (*p && *p != '/' && *p != '?' && *p != '#');
        }
    }
    while (*p) *out++ = *p++;
    *out = '\0';
}

/* The address that ref means on the page base, which may be out itself only if they differ. 0, or -1:
 * too long, or something that is not a page (mailto:, javascript:). */
static int url_join(const char* base, const char* ref, char* out) {
    out[0] = '\0';
    while (h_space(*ref)) ref++;
    int colon = 0;
    while (ref[colon] && ref[colon] != ':' && ref[colon] != '/' && ref[colon] != '?' && ref[colon] != '#') colon++;
    if (ref[colon] == ':') {
        const char* end = ref + h_len(ref);
        if (!h_starts(ref, end, "http://") && !h_starts(ref, end, "https://") && !h_starts(ref, end, "file:/") && !h_starts(ref, end, "about:")) return -1;
        if (h_add(out, URL_MAX, ref) != 0) return -1;
    } else {
        int scheme = 0, host, path, query;
        while (base[scheme] && base[scheme] != ':') scheme++;
        host = scheme + (base[scheme] == ':');
        if (base[host] == '/' && base[host + 1] == '/') host += 2;
        path = host;
        while (base[path] && base[path] != '/' && base[path] != '?' && base[path] != '#') path++;
        query = path;
        while (base[query] && base[query] != '?' && base[query] != '#') query++;
        int keep = path;
        if (ref[0] == '/' && ref[1] == '/') keep = scheme + 1;
        else if (ref[0] == '/') keep = path;
        else if (ref[0] == '?') keep = query;
        else if (ref[0] == '#' || !ref[0]) { keep = query; while (base[keep] && base[keep] != '#') keep++; }
        else { keep = query; while (keep > path && base[keep - 1] != '/') keep--; }
        if (keep >= URL_MAX) return -1;
        for (int i = 0; i < keep; i++) out[i] = base[i];
        out[keep] = '\0';
        if (keep == path && ref[0] != '/' && ref[0] != '?' && ref[0] != '#' && ref[0] && h_add(out, URL_MAX, "/") != 0) return -1;
        if (h_add(out, URL_MAX, ref) != 0) return -1;
    }
    int n = h_len(out);
    while (n && h_space(out[n - 1])) out[--n] = '\0';
    for (int i = 0; i < n; i++) if ((unsigned char)out[i] < ' ') return -1;     /* it goes into a request */
    char* p = out;
    while (*p && *p != ':') p++;
    if (*p) p++;
    if (p[0] == '/' && p[1] == '/') { p += 2; while (*p && *p != '/' && *p != '?' && *p != '#') p++; }
    if (*p == '/') url_clean(p);
    return 0;
}

/* Adds s as part of a form's address. */
static int url_encode(char* out, int max, const char* s) {
    int n = h_len(out);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (n + 4 > max) return -1;
        if (c == ' ') out[n++] = '+';
        else if ((c >= '0' && c <= '9') || (h_lower(c) >= 'a' && h_lower(c) <= 'z') || c == '-' || c == '_' || c == '.') out[n++] = (char)c;
        else { out[n++] = '%'; out[n++] = "0123456789ABCDEF"[c >> 4]; out[n++] = "0123456789ABCDEF"[c & 15]; }
    }
    out[n] = '\0';
    return 0;
}

/* The address a form asks for when field pressed (-1: none) is used. */
static int form_url(const page_t* pg, int form, int pressed, const char* base, char* out) {
    char action[URL_MAX];
    if (form < 0 || form >= pg->form_count || url_join(base, pg->strings + pg->forms[form].action, action) != 0) return -1;
    for (char* p = action; *p; p++) if (*p == '?' || *p == '#') *p = '\0';
    out[0] = '\0';
    h_add(out, URL_MAX, action);
    char sep[2] = "?";
    for (int i = 0; i < pg->field_count; i++) {
        const field_t* f = &pg->fields[i];
        if (f->form != form || !f->name[0] || (f->type == F_SUBMIT && i != pressed)) continue;
        if (h_add(out, URL_MAX, sep) != 0 || url_encode(out, URL_MAX, f->name) != 0 ||
            h_add(out, URL_MAX, "=") != 0 || url_encode(out, URL_MAX, f->value) != 0) return -1;
        sep[0] = '&';
    }
    return 0;
}

/* ── Rows ───────────────────────────────────────────────────────────────── */

#define WORD_MAX 256

static struct {
    page_t* pg;
    int width, row, col, indent;
    int gap;                        /* before the next character: 1 a new row, 2 an empty one too */
    int cell;                       /* a table cell began and is still empty: it stays on its row */
    int space;                      /* a space is due before the next word */
    int pre, head, bold, code, link, form;
    int list[8], depth;             /* 0: with bullets, else the next number */
    char bullet[8];
    char word[WORD_MAX]; short word_link[WORD_MAX], word_style[WORD_MAX]; int word_len;
} lay;

static void put(char c, int link, int style) {
    page_t* pg = lay.pg;
    int col = lay.col++;                /* also when there is no room: a row must end */
    if (pg->text_len >= pg->text_max) return;
    span_t* s = pg->span_count ? &pg->spans[pg->span_count - 1] : 0;
    if (!s || s->row != lay.row || s->link != link || s->style != style || s->col + s->len != col) {
        if (pg->span_count >= pg->span_max) return;
        s = &pg->spans[pg->span_count++];
        *s = (span_t){ lay.row, pg->text_len, (short)col, 0, (short)link, (short)style };
    }
    pg->text[pg->text_len++] = c;
    s->len++;
}

static void new_row(void) { lay.row++; lay.col = lay.indent; }

static void start(void) {               /* something is about to be written */
    if (lay.gap && lay.pg->span_count) lay.row += lay.gap;
    if (lay.gap || !lay.pg->span_count) lay.col = lay.indent;
    lay.gap = 0;
    if (lay.bullet[0]) {
        int n = h_len(lay.bullet);
        lay.col = lay.indent > n ? lay.indent - n - 1 : 0;
        for (int i = 0; i < n; i++) put(lay.bullet[i], -1, 0);
        lay.col = lay.indent;
        lay.bullet[0] = '\0';
    }
}

static void end_word(void) {
    int n = lay.word_len;
    if (!n) return;
    lay.word_len = 0;
    if (lay.gap || lay.bullet[0] || !lay.pg->span_count) { start(); lay.space = 0; }
    if (lay.col > lay.indent && lay.col + lay.space + n > lay.width) { new_row(); lay.space = 0; }
    if (lay.space && lay.col > lay.indent) {
        span_t* last = &lay.pg->spans[lay.pg->span_count - 1];
        int same = last->link == lay.word_link[0];          /* a link's words are underlined together */
        put(' ', same ? last->link : -1, same ? last->style : 0);
    }
    lay.space = 0;
    for (int i = 0; i < n; i++) {
        if (lay.col >= lay.width) new_row();
        put(lay.word[i], lay.word_link[i], lay.word_style[i]);
    }
}

static void need_gap(int g) {
    end_word();
    if (lay.cell) return;
    lay.space = 0;
    if (lay.gap < g) lay.gap = g;
}

static int style_now(void) { return (lay.head ? S_HEAD : 0) | (lay.bold ? S_BOLD : 0) | (lay.pre || lay.code ? S_CODE : 0); }

static void letter(char c) {
    if (lay.word_len == WORD_MAX) end_word();
    lay.cell = 0;
    lay.word[lay.word_len] = c;
    lay.word_link[lay.word_len] = (short)lay.link;
    lay.word_style[lay.word_len++] = (short)style_now();
}

static void character(int c) {
    char buf[2];
    if (lay.pre && (c == '\n' || c == '\t' || c == ' ')) {
        end_word();
        if (c == '\n') {
            if (lay.gap && !lay.space) start();
            new_row();
            lay.space = 0;
            return;
        }
        if (lay.gap || !lay.pg->span_count) start();
        int n = c == '\t' ? 8 - (lay.col - lay.indent) % 8 : 1;
        while (n-- > 0 && lay.col < lay.width) lay.col++;
        return;
    }
    if (h_space(c)) { end_word(); lay.space = 1; return; }
    for (const char* s = h_shown(c, buf); *s; s++) {
        if (*s == ' ' && c != 0xA0) { end_word(); lay.space = 1; }
        else letter(*s);
    }
}

static void characters(const char* s) { for (const char* end = s + h_len(s); s < end; ) character(h_next(&s, end, 0)); }

/* ── Tags ───────────────────────────────────────────────────────────────── */

/* The value of an attribute, its entities resolved, in UTF-8 or as it is. 1 if it is there. */
static int attribute(const char* p, const char* end, const char* want, char* out, int max) {
    out[0] = '\0';
    while (p < end) {
        while (p < end && (h_space(*p) || *p == '/')) p++;
        const char* name = p;
        while (p < end && !h_space(*p) && *p != '=' && *p != '/') p++;
        int found = p - name == h_len(want) && h_starts(name, p, want);
        if (p == name && p < end) p++;
        while (p < end && h_space(*p)) p++;
        if (p >= end || *p != '=') { if (found) return 1; continue; }
        p++;
        while (p < end && h_space(*p)) p++;
        char quote = p < end && (*p == '"' || *p == '\'') ? *p++ : '\0';
        int n = 0;
        while (p < end && (quote ? *p != quote : !h_space(*p))) {
            int c = (unsigned char)*p++;
            if (!found) continue;
            if (c == '&') c = h_entity(&p, end);
            if (n + 4 > max) continue;
            if (c < 0x80 || p[-1] == (char)c) out[n++] = (char)c;
            else if (c < 0x800) { out[n++] = (char)(0xC0 | c >> 6); out[n++] = (char)(0x80 | (c & 63)); }
            else { out[n++] = (char)(0xE0 | (c >> 12 & 15)); out[n++] = (char)(0x80 | (c >> 6 & 63)); out[n++] = (char)(0x80 | (c & 63)); }
        }
        if (p < end && quote) p++;
        if (found) { out[n] = '\0'; return 1; }
    }
    return 0;
}

/* An offset in strings, or -1. */
static int keep_string(const char* s) {
    page_t* pg = lay.pg;
    int n = h_len(s) + 1, at = pg->string_len;
    if (n > pg->string_max - at) return -1;
    for (int i = 0; i < n; i++) pg->strings[at + i] = s[i];
    pg->string_len += n;
    return at;
}

static int in(const char* name, const char* names) {        /* names: " a b c " */
    int n = h_len(name);
    for (const char* p = names; *p; p++) {
        int k = 0;
        while (k < n && p[1 + k] == name[k]) k++;
        if (*p == ' ' && k == n && p[1 + n] == ' ') return 1;
    }
    return 0;
}

static int new_field(int type, const char* name, const char* value, int keep_values) {
    page_t* pg = lay.pg;
    if (pg->field_count >= MAX_FIELDS) return -1;
    field_t* f = &pg->fields[pg->field_count];
    if (!keep_values || f->type != F_TEXT) { f->value[0] = '\0'; h_add(f->value, sizeof f->value, value); }
    f->name[0] = '\0';
    h_add(f->name, sizeof f->name, name);
    f->type = type;
    f->form = lay.form;
    return pg->field_count++;
}

static void input(const char* p, const char* end, int keep_values) {
    char type[16], name[64], value[128], buf[2];
    attribute(p, end, "type", type, sizeof type);
    attribute(p, end, "name", name, sizeof name);
    attribute(p, end, "value", value, sizeof value);
    for (char* t = type; *t; t++) *t = (char)h_lower(*t);
    int checked = attribute(p, end, "checked", buf, sizeof buf);
    if (h_same(type, "hidden") || (checked && in(type, " checkbox radio "))) {
        new_field(F_HIDDEN, name, value[0] || type[0] == 'h' ? value : "on", keep_values);
        return;
    }
    if (in(type, " checkbox radio file reset button color range ")) return;
    int submit = in(type, " submit image "), f = new_field(submit ? F_SUBMIT : F_TEXT, name, value, keep_values);
    if (f < 0) return;
    int link = lay.link;
    end_word();
    lay.space = 1;
    lay.link = -2 - f;
    letter('[');
    const char* s = lay.pg->fields[f].value;
    if (submit) {                                       /* 0xA0: one word, so it stays on one row */
        for (s = *s ? s : "Submit"; *s; s++) character(*s == ' ' ? 0xA0 : (unsigned char)*s);
    } else {
        int n = h_len(s), secret = h_same(type, "password");
        s += n > FIELD_W ? n - FIELD_W : 0;
        for (n = 0; *s; s++, n++) letter(secret ? '*' : (*s >= ' ' && *s < 127 ? *s : '?'));
        for (; n < FIELD_W; n++) letter('_');
    }
    letter(']');
    end_word();
    lay.space = 1;
    lay.link = link;
}

static const char blocks[] = " p div section article header footer main nav aside form fieldset table tr ul ol dl dt dd li h1 h2 h3 h4 h5 h6 blockquote "
                             "pre hr address figure figcaption center body details summary ";
static const char spaced[] = " p ul ol dl h1 h2 h3 h4 h5 h6 blockquote pre table figure ";

static void tag(const char* name, int closing, const char* p, const char* end, int keep_values) {
    page_t* pg = lay.pg;
    char value[URL_MAX];
    int step = closing ? -1 : 1;

    if (in(name, " tr table ")) lay.cell = 0;
    if (in(name, blocks)) need_gap(in(name, spaced) && !(lay.depth > (closing ? 1 : 0) && in(name, " ul ol p ")) ? 2 : 1);

    if (!closing && pg->anchor_count < pg->anchor_max &&
        (attribute(p, end, "id", value, sizeof value) || (name[0] == 'a' && !name[1] && attribute(p, end, "name", value, sizeof value)))) {
        end_word();
        int s = keep_string(value);
        if (s >= 0) pg->anchors[pg->anchor_count++] = (anchor_t){ s, pg->span_count ? lay.row + lay.gap : 0 };
    }

    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2]) lay.head = !closing;
    else if (in(name, " b strong th dt ")) { end_word(); lay.bold += step; if (lay.bold < 0) lay.bold = 0; }
    else if (in(name, " code tt kbd samp ")) { lay.code += step; if (lay.code < 0) lay.code = 0; }
    else if (h_same(name, "pre")) lay.pre = !closing;
    else if (h_same(name, "br")) { end_word(); lay.space = 0; if (lay.gap < 2) lay.gap++; }
    else if (h_same(name, "hr")) {
        start();
        while (lay.col < lay.width) put(' ', -1, S_RULE);
        need_gap(1);
    }
    else if (in(name, " ul ol ")) {
        if (!closing) { if (lay.depth < 8) lay.list[lay.depth] = name[0] == 'o'; lay.depth++; }
        else if (lay.depth) lay.depth--;
        lay.indent = 4 * (lay.depth < 5 ? lay.depth : 5);
        lay.bullet[0] = '\0';
    }
    else if (h_same(name, "li")) {
        lay.bullet[0] = '\0';
        if (!closing) {
            int level = lay.depth > 8 ? 7 : lay.depth - 1, n = level >= 0 ? lay.list[level] : 0, k = 0;
            if (!lay.depth) lay.indent = 4;
            if (!n) h_add(lay.bullet, sizeof lay.bullet, "*");
            else {
                lay.list[level]++;
                if (n > 99) lay.bullet[k++] = (char)('0' + n / 100 % 10);
                if (n > 9) lay.bullet[k++] = (char)('0' + n / 10 % 10);
                lay.bullet[k++] = (char)('0' + n % 10);
                lay.bullet[k++] = '.';
                lay.bullet[k] = '\0';
            }
        }
    }
    else if (in(name, " blockquote dd ")) {
        lay.indent += 4 * step;
        if (lay.indent < 0) lay.indent = 0;
        if (lay.indent > 20) lay.indent = 20;
    }
    else if (in(name, " td th ")) {
        end_word();
        if (!closing) {
            if (!lay.cell && !lay.gap && lay.col > lay.indent) { lay.space = 1; characters("\xC2\xA0"); }
            lay.cell = 1;
        }
    }
    else if (h_same(name, "a")) {
        lay.link = -1;
        if (!closing && attribute(p, end, "href", value, sizeof value) && pg->link_count < pg->link_max && pg->link_count < 32767) {
            int s = keep_string(value);
            if (s >= 0) { pg->links[pg->link_count] = s; lay.link = pg->link_count++; }
        }
    }
    else if (h_same(name, "img") && attribute(p, end, "alt", value, 128) && value[0]) {
        letter('[');
        characters(value);
        letter(']');
    }
    else if (h_same(name, "form")) {
        lay.form = -1;
        if (!closing && pg->form_count < MAX_FORMS) {
            char method[8];
            attribute(p, end, "action", value, sizeof value);
            attribute(p, end, "method", method, sizeof method);
            int s = keep_string(value);
            if (s >= 0) { pg->forms[pg->form_count] = (form_t){ s, h_lower(method[0]) == 'p' }; lay.form = pg->form_count++; }
        }
    }
    else if (h_same(name, "input")) input(p, end, keep_values);
    else if (h_same(name, "button")) {
        if (closing) { if (lay.link <= -2) { letter(']'); lay.link = -1; } }
        else {
            char type[16], fname[64];
            attribute(p, end, "type", type, sizeof type);
            attribute(p, end, "name", fname, sizeof fname);
            attribute(p, end, "value", value, 128);
            int f = lay.form >= 0 && h_lower(type[0]) != 'b' && h_lower(type[0]) != 'r' ? new_field(F_SUBMIT, fname, value, keep_values) : -1;
            if (f >= 0) { end_word(); lay.space = 1; lay.link = -2 - f; letter('['); }
        }
    }
}

/* After the '>' that ends the tag at p; a '>' in quotes does not. */
static const char* tag_end(const char* p, const char* end) {
    char quote = '\0', before = '\0';
    for (; p < end; p++) {
        if (quote) { if (*p == quote) quote = '\0'; }
        else if (*p == '>') return p + 1;
        else if ((*p == '"' || *p == '\'') && before == '=') quote = *p;
        if (!h_space(*p)) before = *p;
    }
    return end;
}

/* Lays out size bytes for rows of width characters. html 0: plain text. keep_values: it is the same
 * page again, and what was typed into its fields stays. */
static void html_layout(page_t* pg, const char* body, int size, int width, int html, int cp1251, int keep_values) {
    pg->text_len = pg->span_count = pg->string_len = pg->link_count = pg->anchor_count = pg->field_count = pg->form_count = 0;
    pg->title[0] = '\0';
    lay.pg = pg;
    lay.width = width < 20 ? 20 : (width > 4000 ? 4000 : width);
    lay.row = lay.col = lay.indent = lay.gap = lay.cell = lay.space = lay.head = lay.bold = lay.code = lay.depth = lay.word_len = 0;
    lay.pre = !html;
    lay.link = lay.form = -1;
    lay.bullet[0] = '\0';

    const char* p = body;
    const char* end = body + size;
    while (p < end) {
        if (html && *p == '&') { p++; character(h_entity(&p, end)); continue; }
        int is_tag = html && *p == '<' && p + 1 < end && (h_lower(p[1]) != p[1] || (p[1] >= 'a' && p[1] <= 'z') || p[1] == '/' || p[1] == '!' || p[1] == '?');
        if (!is_tag) { character(h_next(&p, end, cp1251)); continue; }
        if (h_starts(p, end, "<!--")) {
            for (p += 4; p < end && !h_starts(p, end, "-->"); p++) { }
            p = end - p > 3 ? p + 3 : end;
            continue;
        }
        int closing = p[1] == '/', n = 0;
        char name[16];
        for (p += 1 + closing; p < end && !h_space(*p) && *p != '>' && *p != '/'; p++) if (n < 15) name[n++] = (char)h_lower(*p);
        name[n] = '\0';
        const char* attrs = p;
        p = tag_end(p, end);
        const char* attrs_end = p > attrs && p[-1] == '>' ? p - 1 : p;
        if (!closing && in(name, " script style title textarea select svg template iframe ")) {      /* not for reading, up to the end tag */
            const char* from = p;
            while (p < end && !(*p == '<' && p + 1 < end && p[1] == '/' && h_starts(p + 2, end, name))) p++;
            if (h_same(name, "title") && !pg->title[0]) {
                int k = 0;
                while (from < p) {
                    char buf[2];
                    int c = *from == '&' ? (from++, h_entity(&from, p)) : h_next(&from, p, cp1251);
                    if (h_space(c)) { if (k && k < MAX_TITLE - 1 && pg->title[k - 1] != ' ') pg->title[k++] = ' '; continue; }
                    for (const char* s = h_shown(c, buf); *s && k < MAX_TITLE - 1; s++) pg->title[k++] = *s;
                }
                pg->title[k] = '\0';
            }
            if (p < end) p = tag_end(p, end);
            continue;
        }
        tag(name, closing, attrs, attrs_end, keep_values);
    }
    end_word();
    pg->rows = pg->span_count ? pg->spans[pg->span_count - 1].row + 1 : 0;
}

/* The row of "#name", or -1. */
static int anchor_row(const page_t* pg, const char* name) {
    for (int i = 0; i < pg->anchor_count; i++) if (h_same(pg->strings + pg->anchors[i].name, name)) return pg->anchors[i].row;
    return -1;
}

#endif
