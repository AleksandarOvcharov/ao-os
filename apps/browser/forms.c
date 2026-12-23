/* Fields and buttons. They are part of the page's text, where they keep the room they got when it was read. */
#include "browser.h"

#define BLANK '\xA0'                    /* looks like a space, but a line does not end there */

static void show(page_t* p, const control_t* c, int i, char ch) {
    int at = p->link_at[c->link] + i;
    if (at < p->size) p->text[at] = ch == ' ' ? BLANK : ch;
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
        int n = (int)ao_strlen(s), from = cursor >= c->width ? cursor - c->width + 1 : 0;
        for (int i = 0; i < c->width; i++) show(p, c, i, from + i >= n ? ' ' : c->type == C_PASSWORD ? '*' : s[from + i]);
    }
    if (c->type == C_SELECT) {
        const char* s = c->count ? control_option(p, c, c->at, 1) : "";
        for (int i = 0; i < c->width - 2; i++) show(p, c, i, *s ? *s++ : ' ');
        show(p, c, c->width - 2, ' ');
        show(p, c, c->width - 1, 'v');
    }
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
        while (key && i <= c->count && cp1251_upper(control_option(p, c, (c->at + i) % c->count, 1)[0]) != cp1251_upper((char)key)) i++;
        if (i <= c->count) c->at = (c->at + i) % c->count;
    }
    else return 0;
    control_show(p, c, 0);
    return 1;
}

/* ── What is sent ───────────────────────────────────────────────────────── */

static int add_encoded(char* out, int n, int max, const char* s) {
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (n + 7 > max) return -1;
        if (c == '\r') continue;
        if (c == '\n') { ao_memcpy(out + n, "%0D%0A", 6); n += 6; continue; }     /* the end of a line, as forms write it */
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '_' || c == '.' || c == '*') out[n++] = (char)c;
        else if (c == ' ') out[n++] = '+';
        else {
            out[n++] = '%';
            out[n++] = "0123456789ABCDEF"[c >> 4];
            out[n++] = "0123456789ABCDEF"[c & 15];
        }
    }
    return n;
}

int form_data(const page_t* p, int form, const control_t* button, char* out, int max) {
    static char utf8[3 * 2048];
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
        if (c->edited) {                                /* otherwise the server gets back exactly what it wrote */
            utf8[cp1251_to_utf8(p->hrefs + c->typed, (int)ao_strlen(p->hrefs + c->typed), utf8)] = '\0';
            value = utf8;
        }
        if (n + 2 > max) return -1;
        if (n) out[n++] = '&';
        if ((n = add_encoded(out, n, max, p->hrefs + c->name)) < 0 || n + 2 > max) return -1;
        out[n++] = '=';
        if ((n = add_encoded(out, n, max, value)) < 0) return -1;
    }
    out[n] = '\0';
    return n;
}
