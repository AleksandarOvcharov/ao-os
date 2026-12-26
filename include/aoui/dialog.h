#ifndef AOUI_DIALOG_H
#define AOUI_DIALOG_H

/* Part of aoui.h, which includes it. */

/* ── Boxes that wait for an answer ──────────────────────────────────────── */

/* A character at *at, which goes behind it. 0: there is no room. */
static inline int ui_insert(char* s, int* at, int max, uint32_t character) {
    char c[UTF8_MAX];
    int n = utf8_put(character, c), size = (int)ao_strlen(s);
    if (size + n >= max) return 0;
    for (int i = size; i >= *at; i--) s[i + n] = s[i];
    for (int i = 0; i < n; i++) s[(*at)++] = c[i];
    return 1;
}

/* A key for the text field with the cursor at *at, a place between two characters. max: the bytes of s, with the '\0'. */
static inline void ui_field_key(char* s, int* at, int max, int key) {
    int size = (int)ao_strlen(s);
    if (key >= AO_KEY_UP + AO_KEY_SHIFT && key <= AO_KEY_DELETE + AO_KEY_SHIFT) key -= AO_KEY_SHIFT;
    if (key == AO_KEY_HOME) *at = 0;
    if (key == AO_KEY_END) *at = size;
    if ((key == AO_KEY_LEFT || key == '\b') && *at) *at -= utf8_before(s, *at);
    else if (key == '\b') return;
    uint32_t u;
    int here = *at < size ? utf8_next(s + *at, size - *at, &u) : 0;
    if (key == AO_KEY_RIGHT) *at += here;
    if (key == '\b' || key == AO_KEY_DELETE) ao_strcpy(s + *at, s + *at + here);
    if (key == UI_CTRL('v')) {              /* the first line of what was copied */
        char clip[256];
        int n = ao_clip_get(clip, sizeof clip);
        if (n > (int)sizeof clip) n = (int)sizeof clip - utf8_unfinished(clip, sizeof clip);
        for (int i = 0; i < n; ) {
            i += utf8_next(clip + i, n - i, &u);
            if (!utf8_is_text(u) || !ui_insert(s, at, max, u)) break;
        }
    }
    if (utf8_is_text((uint32_t)key)) ui_insert(s, at, max, (uint32_t)key);
}

/* The same for a field without a cursor of its own: typing goes to its end. Ctrl+U empties it, Ctrl+C copies all of it. */
static inline void ui_line_key(char* s, int max, int key) {
    int at = (int)ao_strlen(s);
    if (key == UI_CTRL('u')) s[0] = '\0';
    else if (key == UI_CTRL('c')) ao_clip_set(s, (uint32_t)at);
    else ui_field_key(s, &at, max, key);
}

/* at: where the cursor is in s, -1: without it */
static inline void ui_draw_field(int x, int y, int w, const char* s, int at) {
    int room = (w - 8) / 8, col = at > 0 ? utf8_count(s, at) : 0, from = col > room - 1 ? col - room + 1 : 0;
    ui_box(x, y, w, 22, 1);
    ui_text(x + 4, y + 3, s + utf8_bytes(s, (int)ao_strlen(s), from), room, UI_TEXT, UI_PAPER);
    if (at >= 0) ao_fill_rect(x + 4 + (col - from) * 8, y + 3, 2, 16, UI_TEXT);
}

/* text (lines separated by '\n'), the buttons of labels ("Yes|No") and, if field is not 0,
 * a text field of at most max - 1 bytes. Returns the button's number, or -1 for Esc and
 * closing the window. Enter is the first button; a letter is the button that starts with it. */
static inline int ui_dialog(const char* text, const char* labels, char* field, int max) {
    char names[64];
    ui_button_t b[4];
    int at = field ? (int)ao_strlen(field) : 0;     /* the cursor in the field */
    int lines = 1, widest = 24, len = 0, row_w = -6, n, answer = -2;
    for (const char* p = text; *p; p++) {
        if (*p == '\n') { lines++; len = 0; } else if (((unsigned char)*p & 0xC0) != 0x80 && ++len > widest) widest = len;
    }
    for (n = 0; labels[n] && n < 63; n++) names[n] = labels[n];
    names[n] = '\0';
    n = ui_row(b, 4, 0, 0, names);
    for (int i = 0; i < n; i++) row_w += b[i].w + 6;
    if (field && widest < 40) widest = 40;
    int w = widest * 8 + 32, h = lines * 16 + (field ? 32 : 0) + UI_BUTTON_H + 40;
    if (w < row_w + 32) w = row_w + 32;

    while (answer == -2) {
        int x = (ui_w - w) / 2, y = (ui_h - h) / 2;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        ui_box(x, y, w, h, 0);
        ao_fill_rect(x + 3, y + 3, w - 6, 3, UI_SELECT);
        const char* p = text;
        for (int i = 0; i < lines; i++) {
            char line[512];
            int k = 0;
            for (; *p && *p != '\n'; p++) if (k < 511) line[k++] = *p;
            if (*p) p++;
            line[k] = '\0';
            ao_draw_text(x + 16, y + 14 + i * 16, line, UI_TEXT, UI_FACE);
        }
        int bx = x + (w - row_w) / 2;
        for (int i = 0; i < n; i++) {
            b[i].x = bx;
            b[i].y = y + h - UI_BUTTON_H - 12;
            bx += b[i].w + 6;
            ui_draw_button(&b[i]);
        }
        int fy = y + 14 + lines * 16 + 6;
        for (;;) {                              /* only the field changes until something is redrawn */
            if (field) ui_draw_field(x + 16, fy, w - 32, field, at);
            ui_event_t e;
            ui_wait(&e);
            if (e.type == UI_CLOSE) { answer = -1; break; }
            if (e.type == UI_RESIZE) { ui_draw(); break; }
            for (int i = 0; i < n; i++) if (ui_clicked(&e, &b[i])) answer = i;
            if (e.type == UI_KEY) {
                if (e.key == '\n') answer = 0;
                if (e.key == 27) answer = -1;
                if (field) {
                    ui_field_key(field, &at, max, e.key);
                } else {
                    for (int i = 0; i < n; i++) if (key_latin(e.key) == (b[i].label[0] | 0x20)) answer = i;
                }
            }
            if (answer != -2) break;
        }
    }
    ui_draw();
    return answer;
}

static inline int ui_message(const char* text, const char* labels) { return ui_dialog(text, labels, 0, 0); }

/* A line of text. 1 if it was given: OK, and not empty. */
static inline int ui_ask(const char* question, char* field, int max) {
    return ui_dialog(question, "OK|Cancel", field, max) == 0 && field[0];
}

#endif
