/* Terminal buffer management: text output, scrolling, editing */
#include "vga.h"
#include "string.h"
#include "display_internal.h"
#include "entropy.h"

/* Shared terminal state (defined here, declared extern in display_internal.h) */
char term_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
uint8_t term_color_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
int term_cols = 80;
int term_rows = 25;
int scroll_offset = 0;
int current_line = 0;
int lines_below = 0;            /* of a text that the cursor went back into: they stay on the screen */
size_t terminal_column;
uint8_t terminal_color;
uint16_t* vga_memory;
int cursor_visible = 1;
int rendering_enabled = 1;

/* While terminal_write() puts a whole string in, the screen is drawn once at
 * the end. Interrupts are off for that time, so nothing else sees the flag. */
static int batching;

static void redraw(void) { if (!batching) terminal_render(); }
static void move_cursor(void) { if (cursor_visible && !batching) terminal_update_cursor(); }

/* While set, what is written goes here instead of the screen (a builtin piped into a program). */
static char* capture;
static uint32_t capture_len, capture_max;

void terminal_capture_start(char* buf, uint32_t max) {
    capture_len = 0;
    capture_max = max;
    capture = buf;
}

uint32_t terminal_capture_stop(void) {
    capture = 0;
    return capture_len;
}

void terminal_initialize(void) {
    current_line = 0;
    terminal_column = 0;
    scroll_offset = 0;
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_memory = (uint16_t*) 0xB8000;
    fb_init();

    for (int i = 0; i < TERM_HISTORY; i++) {
        for (int j = 0; j < TERM_MAX_WIDTH; j++) {
            term_buffer[i][j] = ' ';
            term_color_buffer[i][j] = terminal_color;
        }
    }

    terminal_render();
    terminal_show_cursor();
}

void terminal_setcolor(uint8_t color) {
    terminal_color = color;
}

void terminal_newline(void) {
    terminal_column = 0;
    current_line++;
    if (lines_below) lines_below--;

    if (current_line >= TERM_HISTORY) {
        for (int i = 0; i < TERM_HISTORY - 1; i++) {
            memcpy(term_buffer[i], term_buffer[i + 1], TERM_MAX_WIDTH);
            memcpy(term_color_buffer[i], term_color_buffer[i + 1], TERM_MAX_WIDTH);
        }
        current_line = TERM_HISTORY - 1;
        terminal_select_none();                 /* its lines have moved */
        for (int j = 0; j < TERM_MAX_WIDTH; j++) {
            term_buffer[current_line][j] = ' ';
            term_color_buffer[current_line][j] = terminal_color;
        }
    }

    scroll_offset = 0;
    redraw();
}

void terminal_putchar(char c) {
    /* Red text is an error message: it stays on the screen. */
    if (capture && (terminal_color & 0x0F) != VGA_COLOR_LIGHT_RED) {
        if (capture_len < capture_max) capture[capture_len++] = c;
        return;
    }
    if (c == '\n') {
        terminal_newline();
        move_cursor();
        return;
    }
    if (c == '\t') {
        terminal_column = (terminal_column + 4) & ~(4 - 1);
        if (terminal_column >= (size_t)term_cols) {
            terminal_newline();
        }
        move_cursor();
        return;
    }

    term_buffer[current_line][terminal_column] = c;
    term_color_buffer[current_line][terminal_column] = terminal_color;

    if (++terminal_column == (size_t)term_cols) {
        terminal_newline();
    } else {
        scroll_offset = 0;
        redraw();
    }

    move_cursor();
}

void terminal_write(const char* data, size_t size) {
    uint64_t flags = arch_irq_save();
    batching = 1;
    for (size_t i = 0; i < size; i++)
        terminal_putchar(data[i]);
    batching = 0;
    terminal_render();
    if (cursor_visible) terminal_update_cursor();
    arch_irq_restore(flags);
}

void terminal_writestring(const char* data) {
    terminal_write(data, strlen(data));
}

void terminal_clear(void) {
    terminal_select_none();
    current_line = lines_below = 0;
    terminal_column = 0;
    scroll_offset = 0;

    for (int i = 0; i < TERM_HISTORY; i++) {
        for (int j = 0; j < TERM_MAX_WIDTH; j++) {
            term_buffer[i][j] = ' ';
            term_color_buffer[i][j] = terminal_color;
        }
    }

    terminal_render();
    if (cursor_visible) terminal_update_cursor();
}

void terminal_backspace(void) {
    if (terminal_column > 0) {
        terminal_column--;
        term_buffer[current_line][terminal_column] = ' ';
        term_color_buffer[current_line][terminal_column] = terminal_color;
        scroll_offset = 0;
        terminal_render();
        if (cursor_visible) terminal_update_cursor();
    }
}

void terminal_scroll_up(void) {
    scroll_offset += 1;
    if (scroll_offset > current_line) {
        scroll_offset = current_line;
    }
    terminal_render();
    terminal_update_cursor();
}

void terminal_scroll_down(void) {
    scroll_offset -= 1;
    if (scroll_offset < 0) {
        scroll_offset = 0;
    }
    terminal_render();
    terminal_update_cursor();
}

void terminal_move_cursor(int cells) {
    int at = current_line * term_cols + (int)terminal_column + cells, line = at / term_cols;
    if (at < 0 || line >= TERM_HISTORY) return;
    lines_below += current_line - line;
    if (lines_below < 0) lines_below = 0;
    current_line = line;
    terminal_column = (size_t)(at % term_cols);
    scroll_offset = 0;
    terminal_render();
    if (cursor_visible) terminal_update_cursor();
}

int terminal_get_row(void) {
    return current_line;
}

int terminal_get_column(void) {
    return terminal_column;
}

void terminal_set_cursor(int row, int col) {
    if (row >= 0 && row < TERM_HISTORY) {
        current_line = row;
    }
    if (col >= 0 && col < term_cols) {
        terminal_column = col;
    }
    terminal_update_cursor();
}

int terminal_cols(void) { return term_cols; }
int terminal_rows(void) { return term_rows; }

void terminal_disable_rendering(void) {
    rendering_enabled = 0;
    terminal_hide_cursor();
}

void terminal_enable_rendering(void) {
    rendering_enabled = 1;
    terminal_render();
    terminal_show_cursor();
}
