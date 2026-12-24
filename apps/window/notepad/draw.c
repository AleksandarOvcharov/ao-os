#include "notepad.h"

ui_button_t buttons[4];
int nbuttons;

void draw(void) {
    char title[260];
    int area = ui_h - TOP;
    ao_strcpy(title, dirty ? "* " : "");
    ao_strcpy(title + ao_strlen(title), name[0] ? name : "(no name)");
    ao_fill_rect(0, 0, ui_w, TOP, UI_FACE);
    for (int i = 0; i < nbuttons; i++) ui_draw_button(&buttons[i]);
    ui_text(8, 36, title, (ui_w - 16) / 8, UI_TEXT, UI_FACE);

    int right = PAD + cols() * 8, bottom = PAD + rows() * 16;
    ao_fill_rect(0, TOP, ui_w, PAD, UI_PAPER);
    ao_fill_rect(0, TOP, PAD, area, UI_PAPER);
    ao_fill_rect(right, TOP, ui_w - right, area, UI_PAPER);
    ao_fill_rect(0, TOP + bottom, ui_w, area - bottom, UI_PAPER);

    int p = start_of(top), more = line_of(p) == top;    /* nothing if the text ends above */
    for (int y = 0; y < rows(); y++) {
        char line[256];
        int e = more ? line_end(p) : p, py = TOP + PAD + y * 16;
        for (int k = 0, i = p + left; k < cols(); k++, i++) line[k] = !more || i >= e || (unsigned char)text[i] < ' ' ? ' ' : text[i];
        line[cols()] = '\0';
        int from = sel_from() - p - left, to = sel_to() - p - left;     /* the end of a line counts as a character */
        if (to > e + 1 - p - left) to = e + 1 - p - left;
        if (to > cols()) to = cols();
        if (from < 0) from = 0;
        if (!more || from >= to) from = to = 0;
        ui_text(PAD, py, line, from, UI_TEXT, UI_PAPER);
        ui_text(PAD + from * 8, py, line + from, to - from, UI_SELECT_TEXT, UI_SELECT);
        ui_text(PAD + to * 8, py, line + to, cols() - to, UI_TEXT, UI_PAPER);
        int col = cursor - p - left;
        if (more && cursor >= p && cursor <= e && col >= 0 && col < cols()) ao_fill_rect(PAD + col * 8, py, 2, 16, UI_TEXT);
        more = more && e < size;
        p = e + 1;
    }
}
