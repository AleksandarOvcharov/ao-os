/* Turns HTML into text: no pictures, no styles, no scripts. Whatever the page says, nothing is written outside page_t. */
#include "browser.h"

typedef struct { const char* at; int n; } slice_t;
/* What is of use among the attributes of a tag; at is 0 for those it does not have. */
typedef struct { slice_t href, alt, name, type, value, action, method, enctype, hint; int on, disabled, found; } tag_t;

static page_t* page;
static const char* raw;
static int raw_size;
static const char* wanted;
static uint16_t link;                   /* the link the text belongs to now */
static int bold, heading, pre, depth;   /* how many of these are open */
static int space, breaks;               /* what comes in front of the next character */
static int form, button;                /* open now; button: its link */
static int target_next;                 /* the element that is looked for starts with the next character */
static unsigned unclosed;               /* of the elements whose text is not shown: those with no end in the rest of the page */
static int items[8];                    /* the next number in each list, 0: a list without */

/* ── Writing ────────────────────────────────────────────────────────────── */

static uint16_t attributes(void) {
    return (uint16_t)(link | (heading ? A_HEADING : 0) | (bold ? A_BOLD : 0) | (depth > 3 ? 3 : depth) << A_INDENT);
}

static void put(char c, uint16_t attr) {
    if (page->size == TEXT_MAX) return;
    page->attr[page->size] = attr;
    page->text[page->size++] = c;
}

/* A character that is seen, after the spaces and ends of lines that were due. */
static void emit(char c) {
    if (page->size) for (; breaks; breaks--) { put('\n', 0); space = 0; }
    breaks = 0;
    if (space && page->size && page->text[page->size - 1] != '\n') {
        uint16_t before = page->attr[page->size - 1];
        put(' ', (uint16_t)((before & A_LINK) == link ? before : before & ~A_LINK));    /* a link does not start or end with it */
    }
    space = 0;
    if (target_next) { page->target = page->size; target_next = 0; }
    if (link && page->link_at[link] < 0) page->link_at[link] = page->size;
    put(c, attributes());
}

static void say(const char* s) { while (*s) emit(*s++); }

/* At least n ends of lines before what comes next: 1 a new line, 2 an empty one between. */
static void block(int n) {
    if (breaks < n) breaks = n;
    space = 0;
}

/* ── Characters ─────────────────────────────────────────────────────────── */

/* How a character is written with those the screen has. */
static const char* spelled(uint32_t u) {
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

static int same(slice_t s, const char* word) {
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
static int decode(const char* s, int n, uint32_t* u) {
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

static void text(const char* s, int n) {
    for (int i = 0; i < n; ) {
        uint32_t u;
        if (pre && (s[i] == '\n' || s[i] == '\t' || s[i] == ' ')) {
            if (s[i] == '\n') breaks++;
            else say(s[i] == '\t' ? "    " : " ");
            i++;
            continue;
        }
        i += decode(s + i, n - i, &u);
        const char* t = spelled(u);
        if (*t == ' ') space = 1; else say(t);
    }
}

/* ── Elements ───────────────────────────────────────────────────────────── */

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

/* The end of the element: the place after "</name ... >", or -1. */
static int find_end(int at, slice_t name) {
    for (; at + 2 + name.n <= raw_size; at++) {
        if (raw[at] != '<' || raw[at + 1] != '/') continue;
        int i = 0;
        while (i < name.n && (raw[at + 2 + i] | 32) == (name.at[i] | 32)) i++;
        if (i < name.n) continue;
        while (at < raw_size && raw[at] != '>') at++;
        return at < raw_size ? at + 1 : at;
    }
    return -1;
}

/* The next attribute from *at on; 0 at the end of the tag, where *at is after its '>'. */
static int attribute(int* at, slice_t* name, slice_t* value) {
    int i = *at;
    while (i < raw_size && (is_space(raw[i]) || raw[i] == '/')) i++;
    if (i >= raw_size || raw[i] == '>') { *at = i < raw_size ? i + 1 : i; return 0; }
    name->at = raw + i;
    int start = i++;
    while (i < raw_size && !is_space(raw[i]) && raw[i] != '=' && raw[i] != '>' && raw[i] != '/') i++;
    name->n = i - start;
    value->at = raw + i;
    value->n = 0;
    int after = i;
    while (after < raw_size && is_space(raw[after])) after++;
    if (after < raw_size && raw[after] == '=') {
        i = after + 1;
        while (i < raw_size && is_space(raw[i])) i++;
        char quote = i < raw_size && (raw[i] == '"' || raw[i] == '\'') ? raw[i++] : 0;
        value->at = raw + i;
        start = i;
        while (i < raw_size && (quote ? raw[i] != quote : !is_space(raw[i]) && raw[i] != '>')) i++;
        value->n = i - start;
        if (quote && i < raw_size) i++;
    }
    *at = i;
    return 1;
}

/* An address or a value in the page, with its entities written out. */
static int address(slice_t v, char* out, int max) {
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

/* Puts it among the page's strings: where it is, or 0, which is the empty one. */
static int keep(slice_t v) {
    int at = page->nhrefs, n = address(v, page->hrefs + at, HREF_MAX - at);
    if (n <= 0) return 0;
    page->nhrefs += n + 1;
    return at;
}

/* The same in the screen's characters, with room for more. */
static int keep_shown(slice_t v, int room) {
    int at = page->nhrefs, n = 0;
    if (room > HREF_MAX - at) return 0;
    for (int i = 0; i < v.n; ) {
        uint32_t u;
        i += decode(v.at + i, v.n - i, &u);
        for (const char* t = spelled(u); *t && n < room - 1; t++) page->hrefs[at + n++] = *t;
    }
    page->hrefs[at + n] = '\0';
    page->nhrefs += room;
    return at;
}

static void new_link(int href) {
    if (page->nlinks == LINK_MAX) return;
    link = (uint16_t)++page->nlinks;
    page->link_href[link] = href;
    page->link_at[link] = -1;
}

/* ── Forms ──────────────────────────────────────────────────────────────── */

#define FIELD_W 30                      /* characters */

/* The attributes from *at on, to the end of the tag. */
static tag_t attributes_of(int* at) {
    tag_t t;
    slice_t what, value;
    ao_memset(&t, 0, sizeof t);
    while (attribute(at, &what, &value)) {
        if (same(what, "href")) t.href = value;
        else if (same(what, "alt")) t.alt = value;
        else if (same(what, "type")) t.type = value;
        else if (same(what, "value")) t.value = value;
        else if (same(what, "action")) t.action = value;
        else if (same(what, "method")) t.method = value;
        else if (same(what, "enctype")) t.enctype = value;
        else if (same(what, "placeholder")) t.hint = value;
        else if (same(what, "checked") || same(what, "selected")) t.on = 1;
        else if (same(what, "disabled")) t.disabled = 1;
        else if (same(what, "id") || same(what, "name")) {
            if (same(what, "name")) t.name = value;
            int k = 0;
            while (k < value.n && wanted[k] && wanted[k] == value.at[k]) k++;
            t.found |= wanted[0] && k == value.n && !wanted[k];
        }
    }
    return t;
}

/* 0 also for what is in no form: only scripts could use that. */
static control_t* new_control(int type, const tag_t* t) {
    if (!form || t->disabled || page->ncontrols == CONTROL_MAX || (type != C_HIDDEN && page->nlinks == LINK_MAX)) return 0;
    control_t* c = &page->controls[page->ncontrols];
    ao_memset(c, 0, sizeof *c);
    c->type = (uint8_t)type;
    c->form = form;
    c->on = (uint8_t)t->on;
    c->name = keep(t->name);
    c->value = keep(t->value);
    c->hint = t->hint.n ? keep_shown(t->hint, t->hint.n < 80 ? t->hint.n + 1 : 81) : 0;
    if (type != C_HIDDEN) { new_link(-1 - page->ncontrols); c->link = link; }
    page->ncontrols++;
    return c;
}

/* Room for it in the text; then it is no longer open. */
static void place(control_t* c, int width) {
    c->width = width;
    for (int i = 0; i < width; i++) emit('\xA0');
    link = 0;
    control_show(page, c, 0);
}

static void text_field(int type, const tag_t* t, int room) {
    int typed = keep_shown(t->value, room);
    control_t* c = typed ? new_control(type, t) : 0;
    if (!c) return;
    c->typed = typed;
    c->room = room;
    place(c, FIELD_W);
}

static void input(const tag_t* t) {
    static const char* const others[] = { "button", "reset", "file", "color", "range" };        /* for scripts, or not possible */
    control_t* c;
    for (unsigned i = 0; i < sizeof others / sizeof others[0]; i++) if (same(t->type, others[i])) return;
    if (same(t->type, "hidden")) new_control(C_HIDDEN, t);
    else if (same(t->type, "checkbox") || same(t->type, "radio")) {
        int box = same(t->type, "checkbox");
        tag_t with = *t;
        if (!with.value.at) with.value = (slice_t){ "on", 2 };
        if (!(c = new_control(box ? C_CHECK : C_RADIO, &with))) return;
        emit(box ? '[' : '('); emit('\xA0'); emit(box ? ']' : ')');
        link = 0;
        control_show(page, c, 0);
    } else if (same(t->type, "submit") || same(t->type, "image")) {
        if (!new_control(C_SUBMIT, t)) return;
        slice_t label = t->value.n ? t->value : t->alt.n ? t->alt : (slice_t){ "Send", 4 };
        emit('['); text(label.at, label.n); emit(']');
        link = 0;
    } else text_field(same(t->type, "password") ? C_PASSWORD : C_TEXT, t, 256);
}

/* The list from at to end. */
static void list(const tag_t* t, int at, int end) {
    static const slice_t option = { "option", 6 };
    int first = 0, count = 0, chosen = 0, width = 4;
    while (at < end) {
        if (raw[at] != '<' || end - at < 8) { at++; continue; }
        int k = 0;
        while (k < option.n && (raw[at + 1 + k] | 32) == option.at[k]) k++;
        if (k < option.n || !(is_space(raw[at + 7]) || raw[at + 7] == '>')) { at++; continue; }
        at += 7;
        tag_t o = attributes_of(&at);
        slice_t label = { raw + at, 0 };
        while (at < end && raw[at] != '<') at++;
        label.n = (int)(raw + at - label.at);
        while (label.n && is_space(label.at[0])) { label.at++; label.n--; }
        while (label.n && is_space(label.at[label.n - 1])) label.n--;
        if (o.disabled) continue;
        int from = page->nhrefs, n = address(o.value.at ? o.value : label, page->hrefs + from, HREF_MAX - from);
        if (n < 0) break;
        page->nhrefs += n + 1;
        int shown = keep_shown(label, label.n < 40 ? label.n + 1 : 41);
        if (!shown) { page->nhrefs = from; break; }
        n = (int)ao_strlen(page->hrefs + shown);
        page->nhrefs = shown + n + 1;                   /* the next one comes right after it */
        if (n > width) width = n;
        if (!count) first = from;
        if (o.on) chosen = count;
        if (++count == 1000) break;
    }
    control_t* c = new_control(C_SELECT, t);
    if (!c) return;
    c->options = first;
    c->count = count;
    c->at = chosen;
    place(c, width + 2);
}

static void new_form(const tag_t* t) {
    form = 0;
    if (page->nforms == FORM_MAX) return;
    form = ++page->nforms;
    page->forms[form] = (form_t){ keep(t->action), same(t->method, "post"), same(t->enctype, "multipart/form-data") };
}

static void end_button(void) {
    if (!button) return;
    link = (uint16_t)button;
    if (page->link_at[button] == page->size - 1 && !breaks) say("OK");      /* there was a picture in it */
    breaks = space = 0;
    emit(']');
    link = 0;
    button = 0;
}

/* ── Elements ───────────────────────────────────────────────────────────── */

static void element(slice_t name, int closing, const tag_t* t) {
    static const struct { const char* name; char lines, indent; } blocks[] = {
        {"p", 2, 0}, {"div", 1, 0}, {"tr", 1, 0}, {"table", 2, 0}, {"pre", 2, 0}, {"blockquote", 2, 1}, {"ul", 1, 1}, {"ol", 1, 1}, {"dl", 1, 0}, {"dt", 1, 0}, {"dd", 1, 1},
        {"section", 1, 0}, {"article", 2, 0}, {"header", 1, 0}, {"footer", 2, 0}, {"nav", 1, 0}, {"main", 1, 0}, {"aside", 2, 0}, {"form", 1, 0}, {"fieldset", 1, 0},
        {"figure", 1, 0}, {"figcaption", 1, 0}, {"address", 1, 0}, {"details", 1, 0}, {"summary", 1, 0}, {"center", 1, 0}, {"caption", 1, 0}, {"option", 1, 0}, {"li", 1, 0},
    };
    int step = closing ? -1 : 1;
    if (name.n == 2 && (name.at[0] | 32) == 'h' && name.at[1] >= '1' && name.at[1] <= '6') { block(2); heading = !closing; return; }
    for (unsigned i = 0; i < sizeof blocks / sizeof blocks[0]; i++) {
        if (!same(name, blocks[i].name)) continue;
        int list = same(name, "ul") || same(name, "ol");
        block(list && !depth ? 2 : blocks[i].lines);
        if (blocks[i].indent) {
            depth += step;
            if (depth < 0) depth = 0;
            if (list && !closing && depth < 8) items[depth] = same(name, "ol");
        }
        if (same(name, "pre")) pre = !closing;
        if (same(name, "form")) { form = 0; if (!closing) new_form(t); }
        if (same(name, "li") && !closing) {
            int* number = depth < 8 ? &items[depth] : 0;
            if (number && *number) { char s[12]; ao_itoa((*number)++, s); say(s); say(". "); }
            else say("* ");
        }
        return;
    }
    if (same(name, "br")) { if (!closing) breaks++; space = 0; }
    else if (same(name, "hr")) { block(1); for (int i = 0; i < 40; i++) emit('-'); block(1); }
    else if (same(name, "td") || same(name, "th")) { if (!closing && !breaks && page->size && page->text[page->size - 1] != '\n') { space = 0; say("  "); } }
    else if (same(name, "b") || same(name, "strong")) { bold += step; if (bold < 0) bold = 0; }
    else if (same(name, "a")) {
        link = 0;
        if (!closing && t->href.at) {
            int from = page->nhrefs, n = address(t->href, page->hrefs + from, HREF_MAX - from);
            if (n < 0) return;
            page->nhrefs += n + 1;
            new_link(from);
        }
    }
    else if (same(name, "img") && t->alt.n) { emit('['); text(t->alt.at, t->alt.n); emit(']'); }
    else if (same(name, "input") && !closing) { link = 0; input(t); }
    else if (same(name, "button")) {
        end_button();
        if (closing || same(t->type, "button") || same(t->type, "reset")) return;
        control_t* c = new_control(C_SUBMIT, t);
        if (c) { button = c->link; emit('['); }
    }
}

/* The tag at '<'. Returns the place after it. */
static int tag(int at) {
    static const char* const unseen[] = { "script", "style", "template", "svg", "iframe", "math", "select", "textarea" };
    int closing = raw[at + 1] == '/', i = at + 1 + closing;
    slice_t name = { raw + i, 0 };
    while (i < raw_size && !is_space(raw[i]) && raw[i] != '>' && raw[i] != '/') i++;
    name.n = (int)(raw + i - name.at);
    tag_t t = attributes_of(&i);
    if (closing) { element(name, 1, &t); return i; }
    if (same(name, "base") && t.href.at && !page->base[0]) { if (address(t.href, page->base, URL_MAX) < 0) page->base[0] = '\0'; return i; }
    if (same(name, "title")) {
        int end = unclosed >> 31 ? -1 : find_end(i, name), n = 0;
        if (end < 0) { unclosed |= 1u << 31; return i; }
        if (page->title[0]) return end;
        for (int k = i; k < end && raw[k] != '<'; ) {
            uint32_t u;
            k += decode(raw + k, end - k, &u);
            for (const char* c = spelled(u); *c && n < (int)sizeof page->title - 1; c++) if (*c != ' ' || (n && page->title[n - 1] != ' ')) page->title[n++] = *c;
        }
        page->title[n] = '\0';
        return end;
    }
    for (unsigned k = 0; k < sizeof unseen / sizeof unseen[0]; k++) {
        if (!same(name, unseen[k])) continue;
        int end = unclosed >> k & 1 ? -1 : find_end(i, name);
        if (end < 0) unclosed |= 1u << k;            /* looking again and again would take forever in a big page */
        if (end < 0) return k < 2 ? raw_size : i;
        if (k >= 6) link = 0;
        if (k == 6) list(&t, i, end);
        if (k == 7) {
            int n = 0;                                  /* shortcut: one line, up to 2000 characters; an editor of its own for more */
            while (raw[i + n] != '<') n++;
            t.value = (slice_t){ raw + i, n };
            text_field(C_TEXT, &t, 2048);
        }
        return end;
    }
    if (t.found && page->target < 0) target_next = 1;
    element(name, 0, &t);
    return i;
}

static void start(page_t* p, const char* from, int n, const char* target) {
    page = p;
    raw = from;
    raw_size = n;
    wanted = target;
    link = 0;
    bold = heading = pre = depth = space = breaks = target_next = 0;
    unclosed = 0;
    form = button = 0;
    p->ncontrols = p->nforms = 0;
    ao_memset(items, 0, sizeof items);
    p->size = p->nlinks = 0;
    p->hrefs[0] = '\0';
    p->nhrefs = 1;
    p->title[0] = p->base[0] = '\0';
    p->target = -1;
}

void html_read(page_t* p, const char* from, int n, const char* target) {
    start(p, from, n, target);
    for (int i = 0; i < n; ) {
        int j = i;
        while (j < n && raw[j] != '<') j++;
        text(raw + i, j - i);
        i = j;
        if (i >= n) break;
        char next = i + 1 < n ? raw[i + 1] : ' ';
        char after = i + 2 < n ? raw[i + 2] : ' ';
        if (n - i >= 4 && next == '!' && raw[i + 2] == '-' && raw[i + 3] == '-') {
            for (i += 4; i < n && !(raw[i] == '>' && raw[i - 1] == '-' && raw[i - 2] == '-'); i++) {}
            i++;
        } else if (next == '!' || next == '?') {
            while (i < n && raw[i] != '>') i++;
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
        pre = 1;
        if (j == i) { emit('&'); continue; }        /* it means itself here */
        text(from + i, j - i);
        i = j - 1;
    }
}
