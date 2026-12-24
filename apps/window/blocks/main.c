/* blocks.aob: pieces fall, full rows go away. The arrows move and turn, Space drops, P: pause, N: new. */
#include "aoui.h"
#include "well.h"

#define EDGE 12
#define SIDE 150

static well_t well;
static int paused, best, fell;          /* fell: when the piece last went down by itself */

static const uint32_t colors[KINDS + 1] = { 0x171B28, 0x38C6E0, 0xF0C838, 0xB060E0, 0x58C858, 0xE85058, 0x4878F0, 0xF09038 };

static int size(void) {
    int w = (ui_w - SIDE - 2 * EDGE) / WELL_COLUMNS, h = (ui_h - 2 * EDGE) / WELL_ROWS;
    int s = w < h ? w : h;
    return s < 6 ? 6 : s;
}

static void block(int px, int py, int s, int kind) {
    uint32_t c = colors[kind];
    if (!kind) { ao_fill_rect(px, py, s, s, 0x232A3C); ao_fill_rect(px, py, s - 1, s - 1, c); return; }
    ao_fill_rect(px, py, s, s, c >> 1 & 0x7F7F7F);                              /* a dark edge, a light one */
    ao_fill_rect(px, py, s - 2, s - 2, (c >> 1 & 0x7F7F7F) + 0x7F7F7F);
    ao_fill_rect(px + 2, py + 2, s - 4, s - 4, c);
}

static void line(int y, const char* name, int value) {
    char text[16];
    int x = 2 * EDGE + size() * WELL_COLUMNS;
    ui_text(x, y, name, 14, UI_TEXT, UI_FACE);
    ao_itoa(value, text);
    ui_text(x, y + 18, text, 14, UI_TEXT, UI_FACE);
}

static void draw_well(void) {
    int s = size(), ground = well_ground(&well);
    for (int y = 0; y < WELL_ROWS; y++)
        for (int x = 0; x < WELL_COLUMNS; x++) {
            int i = x - well.x, j = y - well.y, g = y - ground, kind = well.cell[y][x], ghost = 0;
            if (!well.over && i >= 0 && i < 4) {
                if (j >= 0 && j < 4 && piece_at(well.kind, well.turn, i, j)) kind = well.kind + 1;
                else if (!kind && g >= 0 && g < 4 && piece_at(well.kind, well.turn, i, g)) ghost = 1;
            }
            block(EDGE + x * s, EDGE + y * s, s, kind);
            if (ghost) {                                                        /* where it would land */
                ao_fill_rect(EDGE + x * s + 1, EDGE + y * s + 1, s - 3, s - 3, colors[well.kind + 1]);
                ao_fill_rect(EDGE + x * s + 2, EDGE + y * s + 2, s - 5, s - 5, colors[0]);
            }
        }
    int x = 2 * EDGE + s * WELL_COLUMNS;
    ui_text(x, EDGE, "Next", 14, UI_TEXT, UI_FACE);
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) block(x + i * 18, EDGE + 22 + j * 18, 18, piece_at(well.next, 0, i, j) ? well.next + 1 : 0);
    line(EDGE + 110, "Score", well.score);
    line(EDGE + 156, "Best", best);
    line(EDGE + 202, "Rows", well.lines);
    line(EDGE + 248, "Level", well_level(&well));
    ui_text(x, EDGE + 300, well.over ? "Game over" : paused ? "Paused" : "", 14, well.over ? UI_BAD : UI_GOOD, UI_FACE);
    ui_text(x, EDGE + 320, well.over ? "Enter: again" : paused ? "P: go on" : "P: pause", 14, UI_TEXT, UI_FACE);
}

static void draw(void) {
    ao_fill_rect(0, 0, ui_w, ui_h, UI_FACE);
    draw_well();
}

static void start(void) {
    well_start(&well, (uint32_t)ao_uptime() * 2654435761u);
    paused = 0;
    fell = ao_uptime();
}

static void key(int k) {
    if (k == 'n' || (well.over && k == '\n')) { start(); return; }
    if (k == 'p') { paused = !paused; fell = ao_uptime(); }
    if (paused || well.over) return;
    if (k == AO_KEY_LEFT) well_move(&well, -1);
    if (k == AO_KEY_RIGHT) well_move(&well, 1);
    if (k == AO_KEY_UP) well_turn(&well);
    if (k == AO_KEY_DOWN) { well_down(&well); fell = ao_uptime(); }
    if (k == ' ') { well_drop(&well); fell = ao_uptime(); }
}

AO_NEEDS(0);

void _start(void) {
    if (ui_open("Blocks", 2 * EDGE + 10 * 22 + SIDE, 2 * EDGE + 20 * 22, draw) != 0) ao_exit(1);
    ui_every = 2;
    start();
    draw();
    for (;;) {
        ui_event_t e;
        ui_wait(&e);
        if (e.type == UI_CLOSE || (e.type == UI_KEY && cp1251_latin(e.key) == 'q')) break;
        if (e.type == UI_TICK) {
            int wait = 55 - 5 * well_level(&well);              /* hundredths of a second for a row */
            if (paused || well.over || ao_uptime() - fell < (wait > 6 ? wait : 6)) continue;
            fell = ao_uptime();
            well_down(&well);
        }
        if (e.type == UI_KEY) key(cp1251_latin(e.key));
        if (well.score > best) best = well.score;
        if (e.type == UI_RESIZE) draw();
        else draw_well();
    }
    ao_exit(0);
}
