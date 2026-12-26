/* Terminal buffer management: text output, scrolling, editing */
#include "vga.h"
#include "string.h"
#include "utf8.h"
#include "display_internal.h"
#include "entropy.h"
#include "pmm.h"
#include "process.h"

static uint16_t term_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
static uint8_t term_color_buffer[TERM_HISTORY][TERM_MAX_WIDTH];
static uint16_t term_shown[TERM_MAX_HEIGHT][TERM_MAX_WIDTH];

static terminal_t first_terminal = {
    .cols = 80, .rows = 25, .stride = TERM_MAX_WIDTH,
    .text = term_buffer[0], .colors = term_color_buffer[0], .shown = term_shown[0],
};

terminal_t* terminal_first(void) { return &first_terminal; }

terminal_t* terminal_current(void) {
    process_t* p = process_get_current();
    return p && p->term ? p->term : &first_terminal;
}

/* While terminal_write() puts a whole string in, the screen is drawn once at
 * the end. Interrupts are off for that time, so nothing else sees the flag. */
static int batching;

static void redraw(terminal_t* t) { if (!batching) render(t); }
static void move_cursor(terminal_t* t) { if (!batching) show_cursor(t); }

static void blank(terminal_t* t, int line, int lines) {
    for (int i = line * t->stride; i < (line + lines) * t->stride; i++) t->text[i] = ' ';
    memset(t->colors + line * t->stride, t->color, (size_t)(lines * t->stride));
}

/* The terminal, its text, its colors and what is shown lie one after the other. */
static uint64_t pages_for(int cols, int rows) {
    return (sizeof(terminal_t) + (uint64_t)cols * (TERM_HISTORY * 3 + rows * 2) + PAGE_SIZE - 1) / PAGE_SIZE;
}

terminal_t* terminal_new(int cols, int rows, terminal_cell_fn fn, void* window) {
    terminal_t* t = (terminal_t*)(uintptr_t)pmm_alloc_pages(pages_for(cols, rows));
    if (!t) return 0;
    memset(t, 0, sizeof *t);
    t->cols = t->stride = cols;
    t->rows = rows;
    t->color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    t->shown = (uint16_t*)(t + 1);
    t->text = t->shown + cols * rows;
    t->colors = (uint8_t*)(t->text + cols * TERM_HISTORY);
    t->cell = fn;
    t->window = window;
    blank(t, 0, TERM_HISTORY);
    show_nothing(t);
    return t;
}

void terminal_free(terminal_t* t) {
    pmm_free_pages((uint64_t)(uintptr_t)t, pages_for(t->cols, t->rows));
}

void terminal_capture_start(char* buf, uint32_t max) {
    terminal_t* t = terminal_current();
    t->capture_len = 0;
    t->capture_max = max;
    t->capture = buf;
}

uint32_t terminal_capture_stop(void) {
    terminal_t* t = terminal_current();
    t->capture = 0;
    return t->capture_len;
}

void terminal_initialize(void) {
    terminal_t* t = &first_terminal;
    t->color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_memory = (uint16_t*) 0xB8000;
    fb_init(t);
    blank(t, 0, TERM_HISTORY);
    render(t);
    cursor_shape();
    show_cursor(t);
}

void terminal_setcolor(uint8_t color) {
    uint64_t flags = arch_irq_save();
    terminal_current()->color = color;
    arch_irq_restore(flags);
}

static void newline(terminal_t* t) {
    t->column = 0;
    t->line++;
    if (t->lines_below) t->lines_below--;

    if (t->line >= TERM_HISTORY) {
        size_t w = (size_t)t->stride;
        for (size_t i = 0; i < TERM_HISTORY - 1; i++) {
            memcpy(t->text + i * w, t->text + (i + 1) * w, w * sizeof t->text[0]);
            memcpy(t->colors + i * w, t->colors + (i + 1) * w, w);
        }
        t->line = TERM_HISTORY - 1;
        terminal_select_none(t);                /* its lines have moved */
        blank(t, t->line, 1);
    }

    t->scroll_offset = 0;
    redraw(t);
}

static uint16_t cell_of(uint32_t u) { return u > 0xFFFF ? UTF8_BAD : (uint16_t)u; }

static void put_character(terminal_t* t, uint32_t c) {
    if (c == '\n') {
        newline(t);
    } else if (c == '\t') {
        t->column = (t->column + 4) & ~(4 - 1);
        if (t->column >= t->cols) newline(t);
    } else {
        t->text[t->line * t->stride + t->column] = cell_of(c);
        t->colors[t->line * t->stride + t->column] = t->color;
        if (++t->column == t->cols) {
            newline(t);
        } else {
            t->scroll_offset = 0;
            redraw(t);
        }
    }
    move_cursor(t);
}

/* The next byte: a character is there when its last one is. */
static void put(terminal_t* t, char c) {
    /* Red text is an error message: it stays on the screen. */
    if (t->capture && (t->color & 0x0F) != VGA_COLOR_LIGHT_RED) {
        if (t->capture_len < t->capture_max) t->capture[t->capture_len++] = c;
        return;
    }
    t->part[t->part_len++] = c;
    while (t->part_len && utf8_unfinished(t->part, t->part_len) != t->part_len) {
        uint32_t u;
        int k = utf8_next(t->part, t->part_len, &u);
        t->part_len -= k;
        for (int i = 0; i < t->part_len; i++) t->part[i] = t->part[i + k];
        put_character(t, u);
    }
}

void terminal_putchar(char c) {
    uint64_t flags = arch_irq_save();
    put(terminal_current(), c);
    arch_irq_restore(flags);
}

void terminal_write(const char* data, size_t size) {
    uint64_t flags = arch_irq_save();
    terminal_t* t = terminal_current();
    batching = 1;
    for (size_t i = 0; i < size; i++) put(t, data[i]);
    batching = 0;
    render(t);
    move_cursor(t);
    arch_irq_restore(flags);
}

void terminal_writestring(const char* data) {
    terminal_write(data, strlen(data));
}

void terminal_clear(void) {
    uint64_t flags = arch_irq_save();
    terminal_t* t = terminal_current();
    terminal_select_none(t);
    t->line = t->lines_below = t->column = t->scroll_offset = t->part_len = 0;
    blank(t, 0, TERM_HISTORY);
    render(t);
    move_cursor(t);
    arch_irq_restore(flags);
}

void terminal_backspace(void) {
    uint64_t flags = arch_irq_save();
    terminal_t* t = terminal_current();
    t->part_len = 0;
    if (t->column > 0) {
        t->column--;
        t->text[t->line * t->stride + t->column] = ' ';
        t->colors[t->line * t->stride + t->column] = t->color;
        t->scroll_offset = 0;
        render(t);
        move_cursor(t);
    }
    arch_irq_restore(flags);
}

void terminal_scroll_up(void) {
    terminal_t* t = terminal_current();
    if (t->scroll_offset < t->line) t->scroll_offset++;
    render(t);
    show_cursor(t);
}

void terminal_scroll_down(void) {
    terminal_t* t = terminal_current();
    if (t->scroll_offset > 0) t->scroll_offset--;
    render(t);
    show_cursor(t);
}

void terminal_move_cursor(int cells) {
    terminal_t* t = terminal_current();
    int at = t->line * t->cols + t->column + cells, line = at / t->cols;
    if (at < 0 || line >= TERM_HISTORY) return;
    t->lines_below += t->line - line;
    if (t->lines_below < 0) t->lines_below = 0;
    t->line = line;
    t->column = at % t->cols;
    t->scroll_offset = 0;
    render(t);
    move_cursor(t);
}

void terminal_put_line(int line, const char* text, int len, uint8_t color) {
    terminal_t* t = terminal_current();
    if (line < 0 || line >= TERM_HISTORY) return;
    uint16_t* cells = t->text + line * t->stride;
    uint32_t u;
    for (int i = 0; i < t->stride; i++) {
        cells[i] = ' ';
        if (len <= 0) continue;
        int k = utf8_next(text, len, &u);
        cells[i] = cell_of(u);
        text += k;
        len -= k;
    }
    memset(t->colors + line * t->stride, color, (size_t)t->stride);
}

void terminal_set_cursor(int row, int col) {
    terminal_t* t = terminal_current();
    if (row >= 0 && row < TERM_HISTORY) t->line = row;
    if (col >= 0 && col < t->cols) t->column = col;
    render(t);
    show_cursor(t);
}

int terminal_cols(void) { return terminal_current()->cols; }
int terminal_rows(void) { return terminal_current()->rows; }
