/* What a form consists of, while its page is read. What the user does with it later is in controls.c. */
#include "reader.h"

#define FIELD_W 30                      /* characters */

/* 0 also for what is in no form: only scripts could use that. */
static control_t* new_control(int type, const tag_t* t) {
    if (!reader.form || t->disabled || reader.page->ncontrols == CONTROL_MAX || (type != C_HIDDEN && reader.page->nlinks == LINK_MAX)) return 0;
    control_t* c = &reader.page->controls[reader.page->ncontrols];
    ao_memset(c, 0, sizeof *c);
    c->type = (uint8_t)type;
    c->form = reader.form;
    c->on = (uint8_t)t->on;
    c->name = keep(t->name, 0);
    c->value = keep(t->value, 0);
    c->hint = t->hint.n ? keep_shown(t->hint, t->hint.n < 60 ? 3 * t->hint.n + 1 : 181, 0) : 0;
    if (type != C_HIDDEN) { new_link(-1 - reader.page->ncontrols); c->link = reader.link; }
    reader.page->ncontrols++;
    return c;
}

/* Room for it in the text; then it is no longer open. */
static void place(control_t* c, int width) {
    c->width = width;
    for (int i = 0; i < width; i++) emit(0xA0);
    reader.link = 0;
    control_show(reader.page, c, 0);
}

void text_field(int type, const tag_t* t, int room) {
    int typed = keep_shown(t->value, room, 1);
    control_t* c = typed ? new_control(type, t) : 0;
    if (!c) return;
    c->typed = typed;
    c->room = room;
    place(c, FIELD_W);
}

void input_field(const tag_t* t) {
    static const char* const others[] = { "button", "reset", "file", "color", "range" };        /* for scripts, or not possible */
    control_t* c;
    for (unsigned i = 0; i < sizeof others / sizeof others[0]; i++) if (same(t->type, others[i])) return;
    if (same(t->type, "hidden")) new_control(C_HIDDEN, t);
    else if (same(t->type, "checkbox") || same(t->type, "radio")) {
        int box = same(t->type, "checkbox");
        tag_t with = *t;
        if (!with.value.at) with.value = (slice_t){ "on", 2 };
        if (!(c = new_control(box ? C_CHECK : C_RADIO, &with))) return;
        emit(box ? '[' : '('); emit(0xA0); emit(box ? ']' : ')');
        reader.link = 0;
        control_show(reader.page, c, 0);
    } else if (same(t->type, "submit") || same(t->type, "image")) {
        if (!new_control(C_SUBMIT, t)) return;
        slice_t label = t->value.n ? t->value : t->alt.n ? t->alt : (slice_t){ "Send", 4 };
        emit('['); text(label.at, label.n); emit(']');
        reader.link = 0;
    } else text_field(same(t->type, "password") ? C_PASSWORD : C_TEXT, t, 512);
}

/* The list from at to end. */
void list_field(const tag_t* t, int at, int end) {
    static const slice_t option = { "option", 6 };
    int first = 0, count = 0, chosen = 0, width = 4;
    while (at < end) {
        if (reader.raw[at] != '<' || end - at < 8) { at++; continue; }
        int k = 0;
        while (k < option.n && (reader.raw[at + 1 + k] | 32) == option.at[k]) k++;
        if (k < option.n || !(is_space(reader.raw[at + 7]) || reader.raw[at + 7] == '>')) { at++; continue; }
        at += 7;
        tag_t o = attributes_of(&at);
        slice_t label = { reader.raw + at, 0 };
        while (at < end && reader.raw[at] != '<') at++;
        label.n = (int)(reader.raw + at - label.at);
        while (label.n && is_space(label.at[0])) { label.at++; label.n--; }
        while (label.n && is_space(label.at[label.n - 1])) label.n--;
        if (o.disabled) continue;
        int from = reader.page->nhrefs, n = address(o.value.at ? o.value : label, 0, reader.page->hrefs + from, HREF_MAX - from);
        if (n < 0) break;
        reader.page->nhrefs += n + 1;
        int shown = keep_shown(label, label.n < 53 ? 3 * label.n + 1 : 160, 0);
        if (!shown) { reader.page->nhrefs = from; break; }
        n = (int)ao_strlen(reader.page->hrefs + shown);
        reader.page->nhrefs = shown + n + 1;                   /* the next one comes right after it */
        int places = utf8_count(reader.page->hrefs + shown, n);
        if (places > width) width = places < 40 ? places : 40;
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

void new_form(const tag_t* t) {
    reader.form = 0;
    if (reader.page->nforms == FORM_MAX) return;
    reader.form = ++reader.page->nforms;
    reader.page->forms[reader.form] = (form_t){ keep(t->action, 1), same(t->method, "post"), same(t->enctype, "multipart/form-data") };
}

void start_button(const tag_t* t) {
    control_t* c = new_control(C_SUBMIT, t);
    if (c) { reader.button = c->link; emit('['); }
}

void end_button(void) {
    if (!reader.button) return;
    reader.link = (uint16_t)reader.button;
    if (reader.page->link_at[reader.button] == reader.page->size - 1 && !reader.breaks) say("OK");      /* there was a picture in it */
    reader.breaks = reader.space = 0;
    emit(']');
    reader.link = 0;
    reader.button = 0;
}
