/* Screen output of the terminal: VGA text mode or, when the bootloader set one, the framebuffer */
#include "vga.h"
#include "io.h"
#include "gfx.h"
#include "display_internal.h"
#include "entropy.h"

uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) {
    return fg | bg << 4;
}

uint16_t vga_entry(unsigned char uc, uint8_t color) {
    return (uint16_t) uc | (uint16_t) color << 8;
}

uint16_t* vga_memory;

int first_visible_line(const terminal_t* t) {
    int start_line = t->line + t->lines_below - t->rows + 1 - t->scroll_offset;
    return start_line < 0 ? 0 : start_line;
}

static int cursor_row(const terminal_t* t) {
    int row = t->line - first_visible_line(t);
    if (row < 0) row = 0;
    if (row >= t->rows) row = t->rows - 1;
    return row;
}

void render(terminal_t* t) {
    uint64_t flags = arch_irq_save();           /* the desktop draws it too, while text is selected */

    int start_line = first_visible_line(t);
    int cur_row = fb_active ? cursor_row(t) : -1;

    for (int y = 0; y < t->rows; y++) {
        int buffer_line = start_line + y;
        if (buffer_line >= TERM_HISTORY) buffer_line = TERM_HISTORY - 1;
        if (buffer_line < 0) buffer_line = 0;

        for (int x = 0; x < t->cols; x++) {
            uint16_t c = t->text[buffer_line * t->stride + x];
            uint8_t color = t->colors[buffer_line * t->stride + x];
            if (y == cur_row && x == t->column)   /* no hardware cursor: show it inverted */
                color = (uint8_t)(color << 4 | color >> 4);
            if (terminal_is_selected(t, buffer_line, x)) color = SELECTED_COLOR;
            uint16_t entry = vga_entry(glyph_of(c), color);
            if (fb_active) fb_cell(t, y, x, entry);
            else vga_memory[y * t->cols + x] = entry;
        }
    }
    arch_irq_restore(flags);
}

void terminal_cell_at(int x, int y, int* col, int* row) {
    terminal_t* t = terminal_first();
    fb_cell_at(x, y, col, row);
    if (*col < 0) *col = 0;
    if (*row < 0) *row = 0;
    if (*col >= t->cols) *col = t->cols - 1;
    if (*row >= t->rows) *row = t->rows - 1;
}

void terminal_put_cell(int row, int col, uint32_t character, uint8_t color) {
    terminal_t* t = terminal_current();
    if (row < 0 || row >= t->rows || col < 0 || col >= t->cols) return;
    uint16_t entry = vga_entry(glyph_of(character), color);
    if (fb_active) fb_cell(t, row, col, entry);
    else vga_memory[row * t->cols + col] = entry;
}

void show_cursor(terminal_t* t) {
    if (fb_active) { render(t); return; }

    uint16_t pos = (uint16_t)(cursor_row(t) * t->cols + t->column);

    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void cursor_shape(void) {
    if (fb_active) return;
    outb(0x3D4, 0x0A);
    outb(0x3D5, (inb(0x3D5) & 0xC0) | 0x0E);
    outb(0x3D4, 0x0B);
    outb(0x3D5, (inb(0x3D5) & 0xE0) | 0x0F);
}
