/* browser.aob [address]: web pages as text with links, over http and https.
 * Click a link, or Tab and Enter. In a form: type, Enter sends it; the space bar ticks and chooses.
 * Backspace: back. Ctrl+L: the address. Ctrl+R: again. Esc: stop. */
#include "browser.h"

static void page_key(int key) {
    control_t* c = control_of(chosen);
    int scrolls = key == AO_KEY_UP || key == AO_KEY_DOWN || key == AO_KEY_PAGEUP || key == AO_KEY_PAGEDOWN;
    if (key == '\t') choose(1);
    else if (key == 27) chosen = 0;
    else if (is_text(c) && !scrolls) {
        if (key == '\n') { send_form(c->form, 0); return; }
        ui_field_key(page.hrefs + c->typed, &cursor, c->room, key);
        if (cp1251_is_text(key) || key == '\b' || key == AO_KEY_DELETE || key == UI_CTRL('v')) c->edited = 1;
        control_show(&page, c, cursor);
    }
    else if (key == '\n' && chosen) activate(chosen);
    else if (c && key == ' ') activate(chosen);
    else if (c && c->type == C_SELECT && cp1251_is_text(key)) control_press(&page, c, key);
    else if (key == '\b') back();
    else if (key == AO_KEY_UP) scroll_to(top - 1);
    else if (key == AO_KEY_DOWN) scroll_to(top + 1);
    else if (key == AO_KEY_PAGEUP) scroll_to(top - rows() + 1);
    else if (key == AO_KEY_PAGEDOWN || key == ' ') scroll_to(top + rows() - 1);
    else if (key == AO_KEY_HOME) scroll_to(0);
    else if (key == AO_KEY_END) scroll_to(nlines);
    else if (key == AO_KEY_LEFT) choose(-1);
    else if (key == AO_KEY_RIGHT) choose(1);
}

AO_NEEDS(AO_NET);

void _start(void) {
    static char labels[] = "Back|Again";
    if (ui_open("Browser", 720, 520, draw) != 0) ao_exit(1);
    ui_row(buttons, 2, 6, 6, labels);
    show_message("Browser", "Type an address above and press Enter.\n\n"
        "Tab         the next link or field, Enter opens or sends it\nBackspace   back\nCtrl+L      the address\nCtrl+R      load the page again\n\n"
        "Pages are shown as text: without pictures and scripts.\n"
        "Who has logged in stays so until the browser is closed.");
    if (ao_argc() > 1 && ao_strlen(ao_argv(1)) < URL_MAX) { ao_strcpy(field, ao_argv(1)); go(); }
    else field_at = 0;

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_RESIZE) layout(1);
        int key = e.type == UI_KEY ? e.key : 0, from = buttons[1].x + buttons[1].w + 6;
        if (ui_clicked(&e, &buttons[0])) back();
        else if (ui_clicked(&e, &buttons[1]) || key == UI_CTRL('r')) reload();
        else if (key == UI_CTRL('l') || ui_hit(&e, from, 7, ui_w - from - 6, 22)) {
            if (field_at < 0) { field[0] = '\0'; field_at = 0; }        /* a new one; Esc gives the old one back */
            else if (e.type == UI_MOUSE) field_at = (int)ao_strlen(field);
        }
        else if (key && field_at >= 0) {
            if (key == '\n') go();
            else if (key == 27) { ao_strcpy(field, url); field_at = -1; }
            else ui_field_key(field, &field_at, sizeof field, key);
        }
        else if (key) page_key(key);
        else if (ui_hit(&e, ui_w - UI_BAR, TOP, UI_BAR, ui_h - TOP - BOTTOM))
            scroll_to((int)((long)nlines * (e.mouse.y - TOP) / (ui_h - TOP - BOTTOM)) - rows() / 2);
        else if (ui_hit(&e, 0, TOP, ui_w, ui_h - TOP - BOTTOM)) {
            int link = link_at(e.mouse.x, e.mouse.y);
            if (field_at >= 0 && url[0]) ao_strcpy(field, url);
            if (url[0] || link) field_at = -1;
            if (link) activate(link); else chosen = 0;
        }
        else if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) scroll_to(top + 3 * e.mouse.button);
    }
    ao_exit(0);
}
