/* Screen output of the terminal: VGA text mode or, when the bootloader set one, the framebuffer */
#include "vga.h"
#include "io.h"
#include "display_internal.h"
#include "entropy.h"

uint8_t vga_entry_color(enum vga_color fg, enum vga_color bg) {
    return fg | bg << 4;
}

uint16_t vga_entry(unsigned char uc, uint8_t color) {
    return (uint16_t) uc | (uint16_t) color << 8;
}

int first_visible_line(void) {
    int start_line = current_line + lines_below - term_rows + 1 - scroll_offset;
    return start_line < 0 ? 0 : start_line;
}

static int cursor_row(void) {
    int row = current_line - first_visible_line();
    if (row < 0) row = 0;
    if (row >= term_rows) row = term_rows - 1;
    return row;
}

void terminal_render(void) {
    if (!rendering_enabled) return;
    uint64_t flags = arch_irq_save();           /* the desktop draws it too, while text is selected */

    int start_line = first_visible_line();
    int cur_row = (fb_active && cursor_visible) ? cursor_row() : -1;

    for (int y = 0; y < term_rows; y++) {
        int buffer_line = start_line + y;
        if (buffer_line >= TERM_HISTORY) buffer_line = TERM_HISTORY - 1;
        if (buffer_line < 0) buffer_line = 0;

        for (int x = 0; x < term_cols; x++) {
            char c = term_buffer[buffer_line][x];
            uint8_t color = term_color_buffer[buffer_line][x];
            if (y == cur_row && x == (int)terminal_column)   /* no hardware cursor: show it inverted */
                color = (uint8_t)(color << 4 | color >> 4);
            if (terminal_is_selected(buffer_line, x)) color = SELECTED_COLOR;
            uint16_t entry = vga_entry(c, color);
            if (fb_active) fb_cell(y, x, entry);
            else vga_memory[y * term_cols + x] = entry;
        }
    }
    arch_irq_restore(flags);
}

void terminal_cell_at(int x, int y, int* col, int* row) {
    fb_cell_at(x, y, col, row);
    if (*col < 0) *col = 0;
    if (*row < 0) *row = 0;
    if (*col >= term_cols) *col = term_cols - 1;
    if (*row >= term_rows) *row = term_rows - 1;
}

void terminal_put_cell(int row, int col, char c, uint8_t color) {
    if (row < 0 || row >= term_rows || col < 0 || col >= term_cols) return;
    uint16_t entry = vga_entry((unsigned char)c, color);
    if (fb_active) fb_cell(row, col, entry);
    else vga_memory[row * term_cols + col] = entry;
}

void terminal_update_cursor(void) {
    if (fb_active) { terminal_render(); return; }

    uint16_t pos = cursor_row() * term_cols + terminal_column;

    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

void terminal_show_cursor(void) {
    cursor_visible = 1;
    if (!fb_active) {
        outb(0x3D4, 0x0A);
        outb(0x3D5, (inb(0x3D5) & 0xC0) | 0x0E);
        outb(0x3D4, 0x0B);
        outb(0x3D5, (inb(0x3D5) & 0xE0) | 0x0F);
    }
    terminal_update_cursor();
}

void terminal_hide_cursor(void) {
    cursor_visible = 0;
    if (fb_active) { terminal_render(); return; }
    outb(0x3D4, 0x0A);
    outb(0x3D5, 0x20);
}
