/* What is in a window: the pixels that its program drew, or the text of a terminal */
#include "wm.h"
#include "../draw/termfont.h"

#define COLS 80                 /* the most that a terminal in a window has */
#define ROWS 25
#define PAD  8                  /* around the text */

/* The 16 colors of a terminal */
static const uint32_t colors[16] = {
    C_TERM, 0x3D6BE0, 0x4CB860, 0x38AEBF, 0xD9534F, 0xB267D6, 0xD0893C, 0xD6DBE5,
    0x7A8296, 0x7C9CFF, 0x7EE787, 0x6CC7FF, 0xFF7B72, 0xE08CFF, 0xF2CC60, 0xFFFFFF,
};

int terminal_w(int cols) { return cols * TERM_CELL_W + 2 * PAD; }
int terminal_h(int rows) { return rows * TERM_CELL_H + 2 * PAD; }

void terminal_cell(const window_t* win, int x, int y, int* col, int* row) {
    *col = x < PAD ? 0 : (x - PAD) / TERM_CELL_W;
    *row = y < PAD ? 0 : (y - PAD) / TERM_CELL_H;
    if (*col >= win->cols) *col = win->cols - 1;
    if (*row >= win->rows) *row = win->rows - 1;
}

void terminal_damage(const window_t* win, int x0, int y0, int x1, int y1) {
    window_damage_inside(win, PAD + x0 * TERM_CELL_W, PAD + y0 * TERM_CELL_H, (x1 - x0) * TERM_CELL_W, (y1 - y0) * TERM_CELL_H);
}

static void draw_text(canvas_t* c, const window_t* win, int left, int top) {
    static uint16_t cells[COLS * ROWS];
    canvas_fill(c, left, top, win->w, win->h, C_TERM);
    if (win->cols * win->rows > COLS * ROWS || sys_cells(win->id, cells) != 0) return;
    for (int row = 0; row < win->rows; row++) {
        int y = top + PAD + row * TERM_CELL_H;
        if (y >= c->y + c->h || y + TERM_CELL_H <= c->y || y + TERM_CELL_H > top + win->h) continue;      /* or a small screen */
        for (int col = 0; col < win->cols; col++) {
            int x = left + PAD + col * TERM_CELL_W, cell = cells[row * win->cols + col];
            if (x >= c->x + c->w || x + TERM_CELL_W <= c->x || x + TERM_CELL_W > left + win->w) continue;
            if (cell >> 12 == 0 && (cell & 255) == ' ') continue;       /* the background is there, and most of a terminal is empty */
            canvas_glyph(c, x, y, termfont[cell & 255], TERM_CELL_W, TERM_CELL_H, colors[cell >> 8 & 15], colors[cell >> 12 & 15]);
        }
    }
}

void inside_draw(canvas_t* c, const window_t* win) {
    int left = win->x + BORDER, top = win->y + BORDER + TITLE_H;
    int x = left < c->x ? c->x : left, y = top < c->y ? c->y : top;
    int w = (left + win->w > c->x + c->w ? c->x + c->w : left + win->w) - x;
    int h = (top + win->h > c->y + c->h ? c->y + c->h : top + win->h) - y;
    if (w <= 0 || h <= 0) return;
    if (win->terminal) { draw_text(c, win, left, top); return; }
    desk_pixels_t p = { win->id, x - left, y - top, w, h, c->w, c->pixels + (y - c->y) * c->w + (x - c->x) };
    if (sys_pixels(&p) != 0) canvas_fill(c, left, top, win->w, win->h, C_TERM);    /* it closed just now */
}
