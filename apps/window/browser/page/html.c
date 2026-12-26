/* Turns HTML into text: no pictures, no styles, no scripts. */
#include "reader.h"

static void element(slice_t name, int closing, const tag_t* t) {
    static const struct { const char* name; char lines, indent; } blocks[] = {
        {"p", 2, 0}, {"div", 1, 0}, {"tr", 1, 0}, {"table", 2, 0}, {"pre", 2, 0}, {"blockquote", 2, 1}, {"ul", 1, 1}, {"ol", 1, 1}, {"dl", 1, 0}, {"dt", 1, 0}, {"dd", 1, 1},
        {"section", 1, 0}, {"article", 2, 0}, {"header", 1, 0}, {"footer", 2, 0}, {"nav", 1, 0}, {"main", 1, 0}, {"aside", 2, 0}, {"form", 1, 0}, {"fieldset", 1, 0},
        {"figure", 1, 0}, {"figcaption", 1, 0}, {"address", 1, 0}, {"details", 1, 0}, {"summary", 1, 0}, {"center", 1, 0}, {"caption", 1, 0}, {"option", 1, 0}, {"li", 1, 0},
    };
    int step = closing ? -1 : 1;
    if (name.n == 2 && (name.at[0] | 32) == 'h' && name.at[1] >= '1' && name.at[1] <= '6') { block(2); reader.heading = !closing; return; }
    for (unsigned i = 0; i < sizeof blocks / sizeof blocks[0]; i++) {
        if (!same(name, blocks[i].name)) continue;
        int list = same(name, "ul") || same(name, "ol");
        block(list && !reader.depth ? 2 : blocks[i].lines);
        if (blocks[i].indent) {
            reader.depth += step;
            if (reader.depth < 0) reader.depth = 0;
            if (list && !closing && reader.depth < 8) reader.items[reader.depth] = same(name, "ol");
        }
        if (same(name, "pre")) reader.pre = !closing;
        if (same(name, "form")) { reader.form = 0; if (!closing) new_form(t); }
        if (same(name, "li") && !closing) {
            int* number = reader.depth < 8 ? &reader.items[reader.depth] : 0;
            if (number && *number) { char s[12]; ao_itoa((*number)++, s); say(s); say(". "); }
            else say("* ");
        }
        return;
    }
    if (same(name, "br")) { if (!closing) reader.breaks++; reader.space = 0; }
    else if (same(name, "hr")) { block(1); for (int i = 0; i < 40; i++) emit('-'); block(1); }
    else if (same(name, "td") || same(name, "th")) { if (!closing && !reader.breaks && reader.page->size && reader.page->text[reader.page->size - 1] != '\n') { reader.space = 0; say("  "); } }
    else if (same(name, "b") || same(name, "strong")) { reader.bold += step; if (reader.bold < 0) reader.bold = 0; }
    else if (same(name, "a")) {
        reader.link = 0;
        if (!closing && t->href.at) {
            int from = reader.page->nhrefs, n = address(t->href, 1, reader.page->hrefs + from, HREF_MAX - from);
            if (n < 0) return;
            reader.page->nhrefs += n + 1;
            new_link(from);
        }
    }
    else if (same(name, "img") && t->alt.n) { emit('['); text(t->alt.at, t->alt.n); emit(']'); }
    else if (same(name, "input") && !closing) { reader.link = 0; input_field(t); }
    else if (same(name, "button")) {
        end_button();
        if (closing || same(t->type, "button") || same(t->type, "reset")) return;
        start_button(t);
    }
}

/* The tag at '<'. Returns the place after it. */
static int tag(int at) {
    static const char* const unseen[] = { "script", "style", "template", "svg", "iframe", "math", "select", "textarea" };
    int closing = reader.raw[at + 1] == '/', i = at + 1 + closing;
    slice_t name = { reader.raw + i, 0 };
    while (i < reader.raw_size && !is_space(reader.raw[i]) && reader.raw[i] != '>' && reader.raw[i] != '/') i++;
    name.n = (int)(reader.raw + i - name.at);
    tag_t t = attributes_of(&i);
    if (closing) { element(name, 1, &t); return i; }
    if (same(name, "base") && t.href.at && !reader.page->base[0]) { if (address(t.href, 1, reader.page->base, URL_MAX) < 0) reader.page->base[0] = '\0'; return i; }
    if (same(name, "title")) {
        int end = reader.unclosed >> 31 ? -1 : find_end(i, name), n = 0;
        if (end < 0) { reader.unclosed |= 1u << 31; return i; }
        if (reader.page->title[0]) return end;
        for (int k = i; k < end && reader.raw[k] != '<'; ) {
            uint32_t u;
            k += decode(reader.raw + k, end - k, &u);
            const char* c = spelled(u);
            int size = (int)ao_strlen(c);
            if (n + size >= (int)sizeof reader.page->title) break;
            if (*c != ' ' || (n && reader.page->title[n - 1] != ' ')) { ao_memcpy(reader.page->title + n, c, (size_t)size); n += size; }
        }
        reader.page->title[n] = '\0';
        return end;
    }
    for (unsigned k = 0; k < sizeof unseen / sizeof unseen[0]; k++) {
        if (!same(name, unseen[k])) continue;
        int end = reader.unclosed >> k & 1 ? -1 : find_end(i, name);
        if (end < 0) reader.unclosed |= 1u << k;            /* looking again and again would take forever in a big page */
        if (end < 0) return k < 2 ? reader.raw_size : i;
        if (k >= 6) reader.link = 0;
        if (k == 6) list_field(&t, i, end);
        if (k == 7) {
            int n = 0;                                  /* shortcut: one line, up to 4000 bytes; an editor of its own for more */
            while (reader.raw[i + n] != '<') n++;
            t.value = (slice_t){ reader.raw + i, n };
            text_field(C_TEXT, &t, 4096);
        }
        return end;
    }
    if (t.found && reader.page->target < 0) reader.target_next = 1;
    element(name, 0, &t);
    return i;
}

static void start(page_t* p, const char* from, int n, const char* target) {
    reader = (reader_t){ .page = p, .raw = from, .raw_size = n, .wanted = target };
    p->ncontrols = p->nforms = 0;
    p->size = p->nlinks = 0;
    p->hrefs[0] = '\0';
    p->nhrefs = 1;
    p->title[0] = p->base[0] = '\0';
    p->target = -1;
    p->cp1251 = is_1251(from, n);
}

void html_read(page_t* p, const char* from, int n, const char* target) {
    start(p, from, n, target);
    for (int i = 0; i < n; ) {
        int j = i;
        while (j < n && reader.raw[j] != '<') j++;
        text(reader.raw + i, j - i);
        i = j;
        if (i >= n) break;
        char next = i + 1 < n ? reader.raw[i + 1] : ' ';
        char after = i + 2 < n ? reader.raw[i + 2] : ' ';
        if (n - i >= 4 && next == '!' && reader.raw[i + 2] == '-' && reader.raw[i + 3] == '-') {
            for (i += 4; i < n && !(reader.raw[i] == '>' && reader.raw[i - 1] == '-' && reader.raw[i - 2] == '-'); i++) {}
            i++;
        } else if (next == '!' || next == '?') {
            while (i < n && reader.raw[i] != '>') i++;
            i++;
        } else if (((next | 32) >= 'a' && (next | 32) <= 'z') || (next == '/' && (after | 32) >= 'a' && (after | 32) <= 'z')) i = tag(i);
        else { emit('<'); i++; }
    }
    /* Links without text cannot be seen or chosen. */
    for (int k = 1; k <= p->nlinks; k++) if (p->link_at[k] < 0) p->link_at[k] = p->size;
}

void text_read(page_t* p, const char* from, int n) {
    start(p, from, n, "");
    for (int i = 0; i < n; i++) if (from[i] != '\r') {
        int j = i;
        while (j < n && from[j] != '\r' && from[j] != '&') j++;
        reader.pre = 1;
        if (j == i) { emit('&'); continue; }        /* it means itself here */
        text(from + i, j - i);
        i = j - 1;
    }
}
