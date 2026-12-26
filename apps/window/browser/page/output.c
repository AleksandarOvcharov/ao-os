#include "reader.h"

reader_t reader;

static uint16_t attributes(void) {
    return (uint16_t)(reader.link | (reader.heading ? A_HEADING : 0) | (reader.bold ? A_BOLD : 0) | (reader.depth > 3 ? 3 : reader.depth) << A_INDENT);
}

static void put(uint32_t u, uint16_t attr) {
    if (reader.page->size == TEXT_MAX) return;
    reader.page->attr[reader.page->size] = attr;
    reader.page->text[reader.page->size++] = (uint16_t)(u > 0xFFFF ? UTF8_BAD : u);
}

/* A character that is seen, after the spaces and ends of lines that were due. */
void emit(uint32_t u) {
    if (reader.page->size) for (; reader.breaks; reader.breaks--) { put('\n', 0); reader.space = 0; }
    reader.breaks = 0;
    if (reader.space && reader.page->size && reader.page->text[reader.page->size - 1] != '\n') {
        uint16_t before = reader.page->attr[reader.page->size - 1];
        put(' ', (uint16_t)((before & A_LINK) == reader.link ? before : before & ~A_LINK));    /* a link does not start or end with it */
    }
    reader.space = 0;
    if (reader.target_next) { reader.page->target = reader.page->size; reader.target_next = 0; }
    if (reader.link && reader.page->link_at[reader.link] < 0) reader.page->link_at[reader.link] = reader.page->size;
    put(u, attributes());
}

void say(const char* s) {
    uint32_t u;
    while (*s) { s += utf8_next(s, UTF8_MAX, &u); emit(u); }
}

/* At least n ends of lines before what comes next: 1 a new line, 2 an empty one between. */
void block(int n) {
    if (reader.breaks < n) reader.breaks = n;
    reader.space = 0;
}

void text(const char* s, int n) {
    for (int i = 0; i < n; ) {
        uint32_t u;
        if (reader.pre && (s[i] == '\n' || s[i] == '\t' || s[i] == ' ')) {
            if (s[i] == '\n') reader.breaks++;
            else say(s[i] == '\t' ? "    " : " ");
            i++;
            continue;
        }
        i += decode(s + i, n - i, &u);
        const char* t = spelled(u);
        if (*t == ' ') reader.space = 1; else say(t);
    }
}

/* Puts it among the page's strings: where it is, or 0, which is the empty one. */
int keep(slice_t v, int link) {
    int at = reader.page->nhrefs, n = address(v, link, reader.page->hrefs + at, HREF_MAX - at);
    if (n <= 0) return 0;
    reader.page->nhrefs += n + 1;
    return at;
}

/* The same as it is seen or typed, with room for more. */
int keep_shown(slice_t v, int room, int typed) {
    int at = reader.page->nhrefs, n = 0;
    if (room > HREF_MAX - at) return 0;
    for (int i = 0; i < v.n; ) {
        uint32_t u;
        i += decode(v.at + i, v.n - i, &u);
        char one[UTF8_MAX + 1];
        const char* t = one;
        if (typed && utf8_is_text(u)) one[utf8_put(u, one)] = '\0'; else t = spelled(u);
        int k = (int)ao_strlen(t);
        if (n + k >= room) break;
        ao_memcpy(reader.page->hrefs + at + n, t, (size_t)k);
        n += k;
    }
    reader.page->hrefs[at + n] = '\0';
    reader.page->nhrefs += room;
    return at;
}

void new_link(int href) {
    if (reader.page->nlinks == LINK_MAX) return;
    reader.link = (uint16_t)++reader.page->nlinks;
    reader.page->link_href[reader.link] = href;
    reader.page->link_at[reader.link] = -1;
}
