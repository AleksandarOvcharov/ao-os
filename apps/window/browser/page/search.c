/* Looking for words with a search service that gives plain pages, and its answers. */
#include "page.h"

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* Whether p begins with the small letters of word. */
static int starts(const char* p, const char* end, const char* word) {
    while (*word) if (p >= end || lower((unsigned char)*p++) != *word++) return 0;
    return 1;
}

int are_words(const char* typed) {
    const char* end = typed + ao_strlen(typed);
    int address = starts(typed, end, "localhost");
    for (const char* p = typed; *p; p++) {
        if (starts(p, end, "://")) return 0;
        if (*p == ' ') return 1;
        if (*p == '.' || *p == ':') address = 1;
    }
    return !address;
}

int search_address(const char* words, char* out) {
    int n = (int)sizeof SEARCH_URL - 1;
    ao_strcpy(out, SEARCH_URL);
    for (; *words; words++) {
        unsigned char c = (unsigned char)*words;
        if (n > URL_MAX - 4) return -1;
        if (lower(c) >= 'a' && lower(c) <= 'z') out[n++] = (char)c;
        else if (c >= '0' && c <= '9') out[n++] = (char)c;
        else if (c == ' ') out[n++] = '+';
        else { out[n++] = '%'; out[n++] = "0123456789ABCDEF"[c >> 4]; out[n++] = "0123456789ABCDEF"[c & 15]; }
    }
    out[n] = '\0';
    return 0;
}

typedef struct { char* out; int n, max; } search_out_t;

static void s_put(search_out_t* o, const char* s) { while (*s && o->n < o->max - 1) o->out[o->n++] = *s++; }
static void s_char(search_out_t* o, char c) { char one[2] = { c, 0 }; s_put(o, one); }

/* What stands before word, or before the end. */
static const char* s_until(const char* p, const char* end, const char* word) {
    while (p < end && !starts(p, end, word)) p++;
    return p;
}

/* The words from p to end without the tags; signs like &amp; stay as they are. */
static void s_words(search_out_t* o, const char* p, const char* end) {
    for (int tag = 0; p < end; p++) {
        if (*p == '<') { tag = 1; s_char(o, ' '); }
        else if (*p == '>' && tag) tag = 0;
        else if (!tag) s_char(o, *p);
    }
}

/* The address that is written with %3A and so on in p to end. As HTML; short: without "https://", as something to read. */
static void s_address(search_out_t* o, const char* p, const char* end, int shorter) {
    int seen = 0, skip = shorter ? (starts(p, end, "https%3a%2f%2f") ? 14 : starts(p, end, "http%3a%2f%2f") ? 13 : 0) : 0;
    for (p += skip; p < end; p++) {
        int c = (unsigned char)*p;
        if (c == '%' && end - p > 2) {
            c = 0;
            for (int i = 1; i < 3; i++) { int d = lower(p[i]); c = c * 16 + (d >= 'a' && d <= 'f' ? d - 'a' + 10 : d >= '0' && d <= '9' ? d - '0' : 0); }
            p += 2;
        }
        if (shorter && (c & 0xC0) != 0x80 && ++seen > 70) { s_put(o, "..."); return; }
        if (shorter && c == '/' && p + 1 >= end) return;
        if (c == '&') s_put(o, "&amp;");
        else if (c == '"') s_put(o, "%22");
        else if (c == '\'') s_put(o, "%27");
        else if (c == '<') s_put(o, "%3C");
        else if (c == '>') s_put(o, "%3E");
        else if (c > ' ') s_char(o, (char)c);
        else s_put(o, "%20");
    }
}

int search_page(const char* in, int size, char* out, int max) {
    search_out_t o = { out, 0, max };
    const char* end = in + size;
    static const char field[] = "name=\"q\" value=\"", result[] = "<a href=\"/read?a=";
    const char* words = s_until(in, end, field);
    int found = 0;
    if (words >= end) return 0;
    words += sizeof field - 1;
    const char* p = s_until(words, end, "\"");
    s_put(&o, "<title>");
    s_words(&o, words, p);
    s_put(&o, " - Search</title><form action=\"/\"><input name=\"q\" value=\"");
    s_words(&o, words, p);
    s_put(&o, "\"> <input type=submit value=Search></form><hr>");
    for (;;) {
        const char* link = s_until(p, end, result);
        if (link >= end) break;
        link += sizeof result - 1;
        const char* place = link;
        while (place < end && *place != '&' && *place != '"') place++;
        const char* quote = s_until(link, end, "\"");
        const char* name = s_until(quote, end, ">");
        const char* name_end = s_until(name, end, "</a>");
        const char* second = s_until(name_end, end, "<a href=");
        const char* about = s_until(second, end, "</a>");
        if (about >= end || !starts(link, place, "http")) break;
        const char* about_end = s_until(about + 4, end, "<br><br>");
        const char* rule = s_until(about + 4, about_end, "<hr");
        s_put(&o, "<p><code>");
        s_address(&o, link, place, 1);
        s_put(&o, "</code><br><a href=\"");
        s_address(&o, link, place, 0);
        s_put(&o, "\">");
        s_words(&o, name + 1, name_end);
        s_put(&o, "</a><br>");
        s_words(&o, about + 4, rule);
        s_put(&o, "<br><a href=\"/read?a=");
        for (; link < quote; link++) if (*link != '<' && *link != '>') s_char(&o, *link);
        s_put(&o, "\">Only the text</a>");
        found++;
        p = rule;
    }
    if (!found) s_put(&o, "<p>Nothing was found.");
    p = s_until(p, end, "<center>page ");               /* "Page 2 | Next Page" */
    const char* pages = s_until(p, end, "</center>");
    s_put(&o, "<hr>");
    if (pages < end) for (p += 8; p < pages; p++) s_char(&o, *p);
    return found || pages < end ? o.n : 0;
}
