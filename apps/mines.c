/* mines.aob: minesweeper. The left button opens, the right one sets a flag; or the arrows, Space and F. */
#include "aoui.h"
#include "minefield.h"

#define TOP 40

static const int sizes[] = { 9, 12, 16 }, mines[] = { 10, 24, 40 };
static field_t field;
static int level, began, ended, at_x, at_y, with_keys;          /* at: the place the arrows chose */
static char labels[] = "New|Easy|Middle|Hard";
static ui_button_t buttons[4];

static int cell(void) {
    int w = (ui_w - 8) / field.size, h = (ui_h - TOP - 8) / field.size;
    return w < h ? w : h;
}
static int left(void) { return (ui_w - cell() * field.size) / 2; }

static void start(int l) {
    level = l;
    began = ended = 0;
    at_x = at_y = sizes[l] / 2;
    field_new(&field, sizes[l], mines[l], (uint32_t)ao_uptime() * 2654435761u);
}

static void draw_cell(int x, int y) {
    static const uint32_t colors[] = { 0, 0x2458E8, 0x1E8A3C, 0xD0302C, 0x1A2C8C, 0x8C2020, 0x148080, 0x202020, 0x707070 };
    int s = cell(), px = left() + x * s, py = TOP + y * s, c = field.cell[y][x], mx = px + s / 2, my = py + s / 2;
    int open = c & F_OPEN, shown = field.state == F_LOST && c & F_MINE && !(c & F_FLAG);
    uint32_t back = open && c & F_MINE ? 0xE04038 : open || shown ? 0xE4E8F0 : 0x7C9CE8;
    ao_fill_rect(px, py, s, s, with_keys && x == at_x && y == at_y ? 0xFFB020 : 0xB8C0D0);
    ao_fill_rect(px + 2, py + 2, s - 3, s - 3, back);
    if (!open && !shown) ao_fill_rect(px + 2, py + 2, s - 3, 2, 0xA8C0F8);
    if ((open || shown) && c & F_MINE) {
        int r = s / 4;
        for (int i = -r; i <= r; i++) {
            int wide = r;
            while (wide * wide + i * i > r * r + r / 2) wide--;
            ao_fill_rect(mx - wide, my + i, 2 * wide + 1, 1, 0x202430);
        }
        ao_fill_rect(mx - r - 2, my, 2 * r + 5, 1, 0x202430);
        ao_fill_rect(mx, my - r - 2, 1, 2 * r + 5, 0x202430);
        ao_fill_rect(mx - r / 2, my - r / 2, 2, 2, 0xFFFFFF);
    } else if (open && c & F_NEAR) {
        char text[2] = { (char)('0' + (c & F_NEAR)), 0 };
        ao_draw_text(mx - 3, my - 8, text, colors[c & F_NEAR], back);
    } else if (c & F_FLAG) {
        ao_fill_rect(mx + 2, my - 7, 2, 14, 0x202430);
        for (int i = 0; i < 8; i++) ao_fill_rect(mx + 2 - (i < 4 ? i : 7 - i) * 2 - 2, my - 7 + i, (i < 4 ? i : 7 - i) * 2 + 2, 1, 0xE02828);
        if (field.state == F_LOST && !(c & F_MINE)) for (int i = -6; i <= 6; i++) { ao_fill_rect(mx + i, my + i, 2, 1, 0x000000); ao_fill_rect(mx + i, my - i, 2, 1, 0x000000); }
    }
}

static void draw_state(void) {
    char text[48];
    if (field.state == F_WON) ao_strcpy(text, "You won! ");
    else if (field.state == F_LOST) ao_strcpy(text, "A mine. ");
    else {
        ao_itoa(field.mines - field.flags, text);
        ao_strcpy(text + ao_strlen(text), " mines  ");
    }
    ao_itoa(!began ? 0 : ((ended ? ended : ao_uptime()) - began) / 100, text + ao_strlen(text));
    ao_strcpy(text + ao_strlen(text), " s");
    int from = buttons[3].x + buttons[3].w + 10, n = (int)ao_strlen(text), room = (ui_w - 8 - from) / 8;
    char line[64];
    for (int i = 0; i < room - n && i < 40; i++) { line[i] = ' '; line[i + 1] = '\0'; }
    ao_strcpy(line + (room > n ? (room - n < 40 ? room - n : 40) : 0), text);
    ui_text(from, 12, line, room, field.state == F_WON ? 0x1E8A3C : field.state == F_LOST ? 0xC02020 : UI_TEXT, UI_FACE);
}

static void draw(void) {
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    for (int i = 0; i < 4; i++) {
        ui_draw_button(&buttons[i]);
        if (i == level + 1) ao_fill_rect(buttons[i].x, buttons[i].y + UI_BUTTON_H, buttons[i].w, 3, UI_SELECT);
    }
    for (int y = 0; y < field.size; y++) for (int x = 0; x < field.size; x++) draw_cell(x, y);
    draw_state();
}

static void play(int x, int y, int flag) {
    int state = field.state;
    if (state > F_PLAYING) return;
    if (flag) field_flag(&field, x, y);
    else if (field_has(&field, x, y) && field.cell[y][x] & F_OPEN) field_around(&field, x, y);
    else field_open(&field, x, y);
    if (state == F_NEW && field.state != F_NEW) began = ao_uptime();
    if (field.state > F_PLAYING) ended = ao_uptime();
}

static void key(int k) {
    int move = k >= AO_KEY_UP && k <= AO_KEY_RIGHT;
    if (move || k == ' ' || k == 'f' || k == 'F') with_keys = 1;
    if (k == AO_KEY_UP && at_y > 0) at_y--;
    if (k == AO_KEY_DOWN && at_y < field.size - 1) at_y++;
    if (k == AO_KEY_LEFT && at_x > 0) at_x--;
    if (k == AO_KEY_RIGHT && at_x < field.size - 1) at_x++;
    if (k == ' ') play(at_x, at_y, 0);
    if (k == 'f' || k == 'F') play(at_x, at_y, 1);
    if (k == 'n' || k == 'N' || k == '\n') start(level);
    if (k >= '1' && k <= '3') start(k - '1');
}

void _start(void) {
    if (ui_open("Mines", 440, 480, draw) != 0) ao_exit(1);
    ui_every = 50;
    ui_row(buttons, 4, 8, 8, labels);
    start(0);
    draw();
    for (;;) {
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE || (e.type == UI_KEY && (e.key == 'q' || e.key == 'Q'))) break;
        if (e.type == UI_TICK) { draw_state(); continue; }
        if (e.type == UI_KEY) key(e.key);
        for (int i = 0; i < 4; i++) if (ui_clicked(&e, &buttons[i])) start(i ? i - 1 : level);
        if (e.type == UI_MOUSE && e.mouse.type == AO_MOUSE_PRESSED && e.mouse.x >= left() && e.mouse.y >= TOP) {
            with_keys = 0;
            play((e.mouse.x - left()) / cell(), (e.mouse.y - TOP) / cell(), e.mouse.button == AO_MOUSE_RIGHT);
        }
        draw();
    }
    ao_exit(0);
}
