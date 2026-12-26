/* Fields and buttons. They are part of the page's text, where they keep the room they got when it was read. */
#include "page.h"

#define BLANK 0xA0u                    /* looks like a space, but a line does not end there */

static void show(page_t* p, const control_t* c, int i, uint32_t u) {
    int at = p->link_at[c->link] + i;
    if (at < p->size) p->text[at] = (uint16_t)(u == ' ' ? BLANK : u > 0xFFFF ? UTF8_BAD : u);
}

const char* control_option(const page_t* p, const control_t* c, int i, int text) {
    const char* s = p->hrefs + c->options;
    for (i = 2 * i + text; i > 0; i--) s += ao_strlen(s) + 1;
    return s;
}

void control_show(page_t* p, control_t* c, int cursor) {
    if (!c->link) return;
    if (c->type == C_CHECK || c->type == C_RADIO) show(p, c, 1, !c->on ? ' ' : c->type == C_CHECK ? 'x' : '*');
    if (c->type == C_TEXT || c->type == C_PASSWORD) {
        const char* s = p->hrefs + c->typed;
        int col = utf8_count(s, cursor);
        if (col >= c->width) s += utf8_bytes(s, cursor, col - c->width + 1);
        for (int i = 0; i < c->width; i++) {
            uint32_t u = ' ';
            int more = *s != 0;
            if (more) s += utf8_next(s, UTF8_MAX, &u);
            show(p, c, i, more && c->type == C_PASSWORD ? '*' : u);
        }
    }
    if (c->type == C_SELECT) {
        const char* s = c->count ? control_option(p, c, c->at, 1) : "";
        for (int i = 0; i < c->width - 2; i++) {
            uint32_t u = ' ';
            if (*s) s += utf8_next(s, UTF8_MAX, &u);
            show(p, c, i, u);
        }
        show(p, c, c->width - 2, ' ');
        show(p, c, c->width - 1, 'v');
    }
}

/* Whether the text starts with this letter, in any case. */
static int first_is(const char* s, int key) {
    uint32_t u;
    utf8_next(s, UTF8_MAX, &u);
    return utf8_upper(u) == utf8_upper((uint32_t)key);
}

int control_press(page_t* p, control_t* c, int key) {
    if (c->type == C_CHECK && !key) c->on = !c->on;
    else if (c->type == C_RADIO && !key) {
        for (int i = 0; i < p->ncontrols; i++) {
            control_t* other = &p->controls[i];
            if (other->type != C_RADIO || other->form != c->form || ao_strcmp(p->hrefs + other->name, p->hrefs + c->name) != 0) continue;
            other->on = 0;
            control_show(p, other, 0);
        }
        c->on = 1;
    }
    else if (c->type == C_SELECT && c->count) {
        int i = 1;
        while (key && i <= c->count && !first_is(control_option(p, c, (c->at + i) % c->count, 1), key)) i++;
        if (i <= c->count) c->at = (c->at + i) % c->count;
    }
    else return 0;
    control_show(p, c, 0);
    return 1;
}

/* ── What is sent ───────────────────────────────────────────────────────── */

static int add_encoded(const page_t* p, char* out, int n, int max, const char* s) {
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (n + 21 > max) return -1;
        if (c == '\r') continue;
        if (c == '\n') { ao_memcpy(out + n, "%0D%0A", 6); n += 6; continue; }     /* the end of a line, as forms write it */
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '_' || c == '.' || c == '*') out[n++] = (char)c;
        else if (c == ' ') out[n++] = '+';
        else if (c >= 0x80 && p->cp1251) {
            uint32_t u;
            s += utf8_next(s, UTF8_MAX, &u) - 1;
            n += sent_1251(u, out + n);
        } else {
            out[n++] = '%';
            out[n++] = "0123456789ABCDEF"[c >> 4];
            out[n++] = "0123456789ABCDEF"[c & 15];
        }
    }
    return n;
}

int form_data(const page_t* p, int form, const control_t* button, char* out, int max) {
    int n = 0;
    for (int i = 0; i < p->ncontrols; i++) {
        const control_t* c = &p->controls[i];
        const char* value = p->hrefs + c->value;
        if (c->form != form) continue;
        if (c->type == C_SUBMIT) {
            if (!button) button = c;                    /* Enter presses the first one */
            if (c != button) continue;
        }
        if (!p->hrefs[c->name]) continue;
        if ((c->type == C_CHECK || c->type == C_RADIO) && !c->on) continue;
        if (c->type == C_SELECT) {
            if (!c->count) continue;
            value = control_option(p, c, c->at, 0);
        }
        if (c->edited) value = p->hrefs + c->typed;     /* otherwise the server gets back exactly what it wrote */
        if (n + 2 > max) return -1;
        if (n) out[n++] = '&';
        if ((n = add_encoded(p, out, n, max, p->hrefs + c->name)) < 0 || n + 2 > max) return -1;
        out[n++] = '=';
        if ((n = add_encoded(p, out, n, max, value)) < 0) return -1;
    }
    out[n] = '\0';
    return n;
}
