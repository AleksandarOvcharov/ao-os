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
static uint16_t shown[TERM_MAX_HEIGHT][TERM_MAX_WIDTH];   /* what is on the screen now */

/* The 16 text-mode colors as 0x00RRGGBB */
static const uint32_t palette[16] = {
    0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
    0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
};

#define BAR_FG 0xFFFFFF
#define BAR_BG 0x1F3A5F

int fb_init(void) {
    if (!gfx_init()) return 0;

    int cols = gfx_width() / 8;
    int rows = gfx_height() / 16;                 /* the last row is the status bar */
    x0 = (gfx_width() - cols * 8) / 2;
    y0 = (gfx_height() - rows * 16) / 2;
    term_cols = cols > TERM_MAX_WIDTH ? TERM_MAX_WIDTH : cols;
    term_rows = rows - 1 > TERM_MAX_HEIGHT ? TERM_MAX_HEIGHT : rows - 1;
    bar_y = y0 + term_rows * 16;
    gfx_fill_rect(0, bar_y, gfx_width(), 16, BAR_BG);

    memset(shown, 0, sizeof shown);
    fb_active = 1;
    terminal_status_update();
    return 1;
}

static terminal_cell_fn window_cell;             /* set while the terminal is in a window */
static int full_cols, full_rows;

void terminal_to_window(terminal_cell_fn fn, int cols, int rows) {
    uint64_t flags = arch_irq_save();
    if (fn && !window_cell) { full_cols = term_cols; full_rows = term_rows; }
    if (fn || window_cell) {
        term_cols = fn ? cols : full_cols;
        term_rows = fn ? rows : full_rows;
    }
    window_cell = fn;
    scroll_offset = 0;
    if (terminal_column >= (size_t)term_cols) terminal_column = term_cols - 1;
    memset(shown, 0xFF, sizeof shown);
    if (fn) terminal_render();
    arch_irq_restore(flags);
}

void fb_cell(int row, int col, uint16_t entry) {
    if (shown[row][col] == entry) return;
    shown[row][col] = entry;
    if (window_cell) {
        window_cell(row, col, entry & 0xFF, palette[(entry >> 8) & 15], palette[(entry >> 12) & 15]);
        return;
    }
    gfx_draw_char(x0 + col * 8, y0 + row * 16, entry & 0xFF, palette[(entry >> 8) & 15], palette[(entry >> 12) & 15]);
}

void fb_cell_at(int x, int y, int* col, int* row) {
    if (!fb_active) { *col = x / 8; *row = y / 16; return; }
    *col = (x - (int)x0) / 8;
    *row = (y - (int)y0) / 16;
}

/* Draws the whole terminal and the status bar again, after a program drew over them */
void terminal_repaint(void) {
    if (!fb_active) return;
    if (window_cell) {
        memset(shown, 0xFF, sizeof shown);
        terminal_render();
        return;
    }
    gfx_fill_rect(0, 0, gfx_width(), gfx_height(), 0);
    gfx_fill_rect(0, bar_y, gfx_width(), 16, BAR_BG);
    memset(shown, 0xFF, sizeof shown);            /* matches no cell: all are drawn */
    terminal_render();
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
    if (!fb_active || window_cell) return;

    uint32_t secs = timer_get_ticks() / TIMER_HZ;
    char line[TERM_MAX_WIDTH + 1], *p = line;
    p = put_text(p, " AO OS  |  up ");
    p = put_number(p, secs / 3600, 2); *p++ = ':';
    p = put_number(p, secs / 60 % 60, 2); *p++ = ':';
    p = put_number(p, secs % 60, 2);
    p = put_text(p, "  |  RAM free ");
    p = put_number(p, (uint32_t)(pmm_get_free_pages() * 4096 >> 20), 0);
    p = put_text(p, " of ");
    p = put_number(p, (uint32_t)(pmm_get_total_memory() >> 20), 0);
    p = put_text(p, " MB  |  ");
    p = put_text(p, keyboard_bulgarian() ? "\xC1\xC3" : "EN");         /* the keyboard; the letters are BG in Cyrillic */
    while (p - line < term_cols) *p++ = ' ';
    *p = 0;
    line[term_cols] = 0;
    gfx_draw_string(x0, bar_y, line, BAR_FG, BAR_BG);
}
