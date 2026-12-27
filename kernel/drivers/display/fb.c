/* The terminal on the framebuffer: a grid of 8x16 cells with a status bar under it */
#include "vga.h"
#include "keyboard.h"
#include "gfx.h"
#include "timer.h"
#include "pmm.h"
#include "string.h"
#include "display_internal.h"
#include "entropy.h"

int fb_active;

static uint32_t x0, y0, bar_y;
static volatile int bar_covered;        /* the program in front drew over the bar: not again until it ends */

/* The 16 text-mode colors as 0x00RRGGBB */
static const uint32_t palette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

#define BAR_FG 0xFFFFFF
#define BAR_BG 0x1F3A5F

int fb_init(terminal_t* t) {
    if (!gfx_init()) return 0;

    int cols = gfx_width() / 8;
    int rows = gfx_height() / 16;                 /* the last row is the status bar */
    x0 = (gfx_width() - cols * 8) / 2;
    y0 = (gfx_height() - rows * 16) / 2;
    t->cols = cols > TERM_MAX_WIDTH ? TERM_MAX_WIDTH : cols;
    t->rows = rows - 1 > TERM_MAX_HEIGHT ? TERM_MAX_HEIGHT : rows - 1;
    bar_y = y0 + t->rows * 16;
    gfx_fill_rect(0, bar_y, gfx_width(), 16, BAR_BG);

    fb_active = 1;
    terminal_status_update();
    return 1;
}

void show_nothing(terminal_t* t) {
    memset(t->shown, 0xFF, (size_t)(t->rows * t->stride) * sizeof t->shown[0]);     /* matches no cell */
}

void terminal_to_window(terminal_cell_fn fn, void* window, int cols, int rows) {
    static int full_cols, full_rows;
    uint64_t flags = arch_irq_save();
    terminal_t* t = terminal_first();
    if (fn && !t->cell) { full_cols = t->cols; full_rows = t->rows; }
    if (fn || t->cell) {
        t->cols = fn ? cols : full_cols;
        t->rows = fn ? rows : full_rows;
    }
    t->cell = fn;
    t->window = window;
    t->scroll_offset = 0;
    if (t->column >= t->cols) t->column = t->cols - 1;
    show_nothing(t);
    if (fn) render(t);
    arch_irq_restore(flags);
}

void fb_cell(terminal_t* t, int row, int col, uint16_t entry) {
    uint16_t* shown = &t->shown[row * t->stride + col];
    if (*shown == entry) return;
    *shown = entry;
    if (t->cell) {
        t->cell(t->window, row, col, entry & 0xFF, palette[(entry >> 8) & 15], palette[(entry >> 12) & 15]);
        return;
    }
    gfx_draw_char(x0 + col * 8, y0 + row * 16, entry & 0xFF, palette[(entry >> 8) & 15], palette[(entry >> 12) & 15]);
}

void fb_cell_at(int x, int y, int* col, int* row) {
    if (!fb_active) { *col = x / 8; *row = y / 16; return; }
    *col = (x - (int)x0) / 8;
    *row = (y - (int)y0) / 16;
}

void terminal_status_cover(int64_t bottom) { if (bottom > (int64_t)bar_y) bar_covered = 1; }

/* Draws the whole terminal and the status bar again, after a program drew over them */
void terminal_repaint(void) {
    if (!fb_active) return;
    bar_covered = 0;
    terminal_t* t = terminal_current();
    show_nothing(t);
    if (t->cell) { render(t); return; }
    gfx_fill_rect(0, 0, gfx_width(), gfx_height(), 0);
    gfx_fill_rect(0, bar_y, gfx_width(), 16, BAR_BG);
    render(t);
    terminal_status_update();
}

static char* put_number(char* p, uint32_t n, int digits) {   /* digits 0: as many as needed */
    char tmp[10];
    int len = 0;
    do { tmp[len++] = '0' + n % 10; n /= 10; } while (n || len < digits);
    while (len) *p++ = tmp[--len];
    return p;
}

static char* put_text(char* p, const char* s) {
    while (*s) *p++ = *s++;
    return p;
}

/* Called once a second from the timer interrupt: it only touches the bar's own pixels */
void terminal_status_update(void) {
    const terminal_t* t = terminal_first();
    if (!fb_active || t->cell || bar_covered) return;

    uint32_t secs = timer_get_ticks() / TIMER_HZ;
    char line[2 * TERM_MAX_WIDTH + 1], *p = line;
    p = put_text(p, " AO OS  |  up ");
    p = put_number(p, secs / 3600, 2); *p++ = ':';
    p = put_number(p, secs / 60 % 60, 2); *p++ = ':';
    p = put_number(p, secs % 60, 2);
    p = put_text(p, "  |  RAM free ");
    p = put_number(p, (uint32_t)(pmm_get_free_pages() * 4096 >> 20), 0);
    p = put_text(p, " of ");
    p = put_number(p, (uint32_t)(pmm_get_total_memory() >> 20), 0);
    p = put_text(p, " MB  |  ");
    p = put_text(p, keyboard_bulgarian() ? "БГ" : "EN");         /* the keyboard */
    *p = 0;
    for (int n = utf8_count(line, (int)(p - line)); n < t->cols; n++) *p++ = ' ';
    *p = 0;
    line[utf8_bytes(line, (int)(p - line), t->cols)] = 0;
    gfx_draw_string(x0, bar_y, line, BAR_FG, BAR_BG);
}
