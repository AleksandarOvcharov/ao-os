/* todo.aob: things to do, kept in todo.txt in the user's folder as "[ ] text" and "[x] text". Type and press Enter to add one;
 * with nothing typed Enter or Space ticks the chosen one off. Delete removes it. */
#include "aoui.h"
#include "shared/keep.h"

#define FILE_NAME "todo.txt"
#define TOP 44
#define LONGEST (KEEP_LINE - 5)         /* without the box in front */

static char typed[LONGEST + 1];
static char labels[] = "Delete|Remove done";
static ui_button_t buttons[2];

static void row(int i, char* out) { ao_strcpy(out, kept[i]); }
static ui_list_t list = { .text = row };

static int done(int i) { return kept[i][1] == 'x'; }

static void draw(void) {
    int left = 0, room = (ui_w - 32) / 8, size = (int)ao_strlen(typed);
    char text[LONGEST + 2], state[64];
    for (int i = 0; i < keeps; i++) left += !done(i);
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    ui_box(12, 12, ui_w - 24, 24, 1);
    if (size) {
        ao_strcpy(text, typed + (size > room - 1 ? size - room + 1 : 0));
        ao_strcpy(text + ao_strlen(text), "_");
        ui_text(16, 16, text, room, UI_TEXT, UI_PAPER);
    } else ui_text(16, 16, "What is there to do? Type it and press Enter.", room, UI_COLOR(0x7A8296, 0x9AA1B5), UI_PAPER);
    list.x = 12;
    list.y = TOP;
    list.w = ui_w - 24;
    list.h = ui_h - TOP - 44;
    list.count = keeps;
    ui_draw_list(&list);
    for (int i = 0; i < 2; i++) { buttons[i].y = ui_h - 34; ui_draw_button(&buttons[i]); }
    ao_itoa(left, state);
    ao_strcpy(state + ao_strlen(state), left ? " to do" : keeps ? " to do: all is done" : " to do");
    ao_draw_text(ui_w - 12 - 8 * (int)ao_strlen(state), ui_h - 30, state, left || !keeps ? UI_TEXT : UI_GOOD, UI_FACE);
}

static void tick(void) {
    if (!keeps) return;
    kept[list.at][1] = done(list.at) ? ' ' : 'x';
    keep_save(FILE_NAME);
}

static void add(void) {
    char text[KEEP_LINE] = "[ ] ";
    ao_strcpy(text + 4, typed);
    if (!keep_add(keeps, text)) return;
    typed[0] = '\0';
    list.count = keeps;
    list.at = keeps - 1;
    ui_list_show(&list);
    keep_save(FILE_NAME);
}

static void remove_done(void) {
    int before = keeps;
    for (int i = keeps - 1; i >= 0; i--) if (done(i)) keep_remove(i);
    if (keeps != before) keep_save(FILE_NAME);
}

/* Lines that somebody wrote in notepad get their box. */
static void add_boxes(void) {
    for (int i = 0; i < keeps; i++) {
        char* t = kept[i];
        if (t[0] == '[' && (t[1] == ' ' || t[1] == 'x' || t[1] == 'X') && t[2] == ']' && t[3] == ' ') { t[1] |= 32; continue; }
        for (int k = (int)ao_strlen(t); k >= 0; k--) t[k + 4] = t[k];
        t[0] = '['; t[1] = ' '; t[2] = ']'; t[3] = ' ';
    }
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    if (ui_open("To-do", 420, 360, draw) != 0) ao_exit(1);
    ui_row(buttons, 2, 12, 0, labels);
    ao_chdir("");
    if (keep_load(FILE_NAME, LONGEST) != 0) {
        keeps = 0;
        draw();
        ui_message("todo.txt in your folder cannot be kept by this program: it is too long, or has\nletters that would be lost. Notepad can open it.", "OK");
        ao_exit(1);
    }
    add_boxes();
    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) break;
        if (e.type == UI_KEY && e.key == '\n' && typed[0]) add();
        else if (e.type == UI_KEY && (e.key == '\n' || (e.key == ' ' && !typed[0]))) tick();
        else if (ui_clicked(&e, &buttons[0]) || (e.type == UI_KEY && e.key == AO_KEY_DELETE)) {
            if (keeps) { keep_remove(list.at); keep_save(FILE_NAME); }
        } else if (ui_clicked(&e, &buttons[1])) remove_done();
        else {
            if (ui_list_event(&list, &e)) tick();
            else if (ui_hit(&e, list.x, list.y + 2, 32, keeps * UI_ROW) && ui_hit(&e, list.x, list.y + 2, 32, ui_list_rows(&list) * UI_ROW)) tick();
            if (e.type == UI_KEY) ui_line_key(typed, sizeof typed, e.key);
        }
    }
    ao_exit(0);
}
