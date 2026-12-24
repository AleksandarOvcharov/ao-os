/* notepad.aob [file]: a text editor. Ctrl+N: new, Ctrl+O: open, Ctrl+S: save, Ctrl+Q: quit.
 * The mouse or Shift with the arrows, Home and End selects; Ctrl+A: all, Ctrl+C: copy, Ctrl+X: cut, Ctrl+V: paste.
 * Ctrl+Z: undo, Ctrl+F: find, Ctrl+G: the next one. */
#include "notepad.h"

static int selecting;               /* the mouse button went down in the text */

static void open_file(void) {
    char file[256] = "";
    if (may_lose() && ui_ask("Open the file:", file, sizeof file)) load(file);
}

AO_NEEDS(AO_READ | AO_WRITE);

void _start(void) {
    static char labels[] = "New|Open|Save|Save as|Find";
    if (ui_open("Notepad", 560, 400, draw) != 0) ao_exit(1);
    ui_drags = 1;
    nbuttons = ui_row(buttons, 5, 6, 6, labels);

    char file[256] = "";                    /* a name with spaces comes in pieces */
    for (int i = 1, n = 0; i < ao_argc(); i++) {
        if (i > 1) file[n++] = ' ';
        ao_strcpy(file + n, ao_argv(i));
        n += (int)ao_strlen(ao_argv(i));
    }
    if (file[0]) load(file);

    for (;;) {
        draw();
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE) {
            if (may_lose()) break;
            continue;
        }
        int key = e.type == UI_KEY ? e.key : 0;
        int pressed = e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_PRESSED;
        int in_text = ui_hit(&e, 0, TOP, ui_w, ui_h - TOP);
        if (pressed) selecting = in_text;
        if (ui_clicked(&e, &buttons[0]) || key == UI_CTRL('n')) { if (may_lose()) empty(); }
        else if (ui_clicked(&e, &buttons[1]) || key == UI_CTRL('o')) open_file();
        else if (ui_clicked(&e, &buttons[2]) || key == UI_CTRL('s')) save(0);
        else if (ui_clicked(&e, &buttons[3])) save(1);
        else if (ui_clicked(&e, &buttons[4]) || key == UI_CTRL('f')) find();
        else if (key == UI_CTRL('g')) find_next();
        else if (key == UI_CTRL('c')) copy();
        else if (key == UI_CTRL('a')) { mark = 0; cursor = size; goal = cursor - line_start(cursor); }
        else if (key) edit_key(key);
        else if (in_text || (selecting && e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_MOVED)) {
            int line = e.mouse.y < TOP ? top - 1 : top + (e.mouse.y - TOP - PAD) / 16;
            put_cursor(line < 0 ? 0 : line, left + (e.mouse.x - PAD + 4) / 8);
            if (in_text) mark = cursor;
            follow();                       /* a drag past the edge scrolls */
            goal = cursor - line_start(cursor);
        } else if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_WHEEL) {
            int last = line_of(size);
            top += 3 * e.mouse.button;
            if (top > last) top = last;
            if (top < 0) top = 0;
        }
    }
    ao_exit(0);
}
