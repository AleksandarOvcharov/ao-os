/* The edit command: the text on the screen, and in its file */
#include "editor_internal.h"
#include "vga.h"
#include "keyboard.h"
#include "fs.h"
#include "string.h"
#include "cp1251.h"
#include "pmm.h"
#include "process.h"

#define KEY_ESC 27
#define KEY_CTRL_S 19

#define EDITOR_PAGES ((sizeof(editor_t) + PAGE_SIZE - 1) / PAGE_SIZE)

static int put(char* line, int at, int end, const char* s) {
    while (*s && at < end) line[at++] = *s++;
    return at;
}

static int put_number(char* line, int at, int end, int n) {
    char digits[12];
    int i = sizeof digits - 1;
    digits[i] = '\0';
    do { digits[--i] = (char)('0' + n % 10); n /= 10; } while (n);
    return put(line, at, end, digits + i);
}

static void draw_status(const editor_t* e, const char* filename, int row) {
    char line[TERM_MAX_WIDTH + 64], info[80];
    int number = 1, n = 0;
    for (int i = 0; i < e->cursor; i++) number += e->text[i] == '\n';
    n = put(info, n, sizeof info, "Ln:");
    n = put_number(info, n, sizeof info, number);
    n = put(info, n, sizeof info, ",C:");
    n = put_number(info, n, sizeof info, edit_column(e, e->cursor) + 1);
    n = put(info, n, sizeof info, " | ");
    n = put_number(info, n, sizeof info, e->size);
    n = put(info, n, sizeof info, "/");
    n = put_number(info, n, sizeof info, EDITOR_BUFFER_SIZE - 1);
    n = put(info, n, sizeof info, " | ESC:Exit Ctrl+S:Save");

    memset(line, ' ', sizeof line);
    int name = utf8_bytes(filename, utf8_cut(filename, 60), 29), at = 1 + name;
    memcpy(line + 1, filename, (size_t)name);
    int end = e->cols + name - utf8_count(filename, name);        /* the line in bytes */
    if (e->status[0]) at = put(line, put(line, at, at + 3, " - "), at + 30, e->status);
    if (end - n > at) at = end - n;
    memcpy(line + at, info, (size_t)(at + n > end ? end - at : n));
    terminal_put_line(row, line, end, vga_entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY));
}

static void draw(editor_t* e, const char* filename) {
    int rows = terminal_rows() - 1, row = 0;
    edit_follow(e, rows);
    int at = edit_row(e, e->cursor);
    for (int y = 0, p = e->top; y < rows; y++) {
        char line[4 * TERM_MAX_WIDTH];
        int col = 0, n = 0, next = p < 0 ? -1 : edit_next_row(e, p), end = next < 0 ? e->size : next;
        if (p == at) row = y;
        for (int i = p; p >= 0 && i < end && e->text[i] != '\n'; i++) {
            int cells = edit_cell(e->text[i], col);
            col += cells;
            if ((unsigned char)e->text[i] >= ' ') line[n++] = e->text[i];
            else for (int k = 0; k < cells; k++) line[n++] = ' ';
        }
        terminal_put_line(y, line, n, vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        p = next;
    }
    draw_status(e, filename, rows);
    terminal_set_cursor(row, edit_column(e, e->cursor));
}

static int save(const editor_t* e, const char* filename) {
    int size = e->old ? cp1251_from_utf8(e->text, e->size, 0) : -1;
    if (size < 0) return fs_create(filename, e->text, (uint32_t)e->size);      /* also an old one, once it has other characters */
    uint64_t pages = (uint64_t)size / PAGE_SIZE + 1;
    char* text = (char*)(uintptr_t)pmm_alloc_pages(pages);
    if (!text) return -1;
    cp1251_from_utf8(e->text, e->size, text);
    int r = fs_create(filename, text, (uint32_t)size);
    pmm_free_pages((uint64_t)(uintptr_t)text, pages);
    return r;
}

static void edit(editor_t* e, const char* filename) {
    e->cols = terminal_cols();
    e->top = e->old = e->size = 0;
    e->status = "New file";

    uint32_t size = UINT32_MAX;        /* left alone when there is no such file */
    if (fs_read(filename, e->text, &size, EDITOR_BUFFER_SIZE - 1) == 0) {
        e->size = text_from_file(e->text, (int)size, EDITOR_BUFFER_SIZE - 1, &e->old);
        if (e->size < 0) {
            terminal_writestring("Cannot open: file is too large as UTF-8\n");
            return;
        }
        e->status = "Loaded";
    } else if (size != UINT32_MAX) {
        /* Editing it as an empty file would save over it. */
        terminal_writestring("Cannot open: file is too large or unreadable\n");
        return;
    }
    e->cursor = e->size;
    e->goal = edit_column(e, e->cursor);

    terminal_clear();
    int ok, save_failed = 0;           /* Esc was refused once */
    for (int drawn = 0;;) {
        int key = keyboard_getchar();
        if (key == 0) {                /* a paste is drawn once */
            if (!drawn) draw(e, filename);
            drawn = 1;
            process_idle();
            continue;
        }
        drawn = 0;
        if (key == KEY_ESC) {
            ok = save(e, filename) == 0;
            if (ok || save_failed) break;
            save_failed = 1;           /* stay, so the text is not lost unnoticed */
            e->status = "SAVE FAILED, Esc again";
            continue;
        }
        save_failed = 0;
        if (key == KEY_CTRL_S) e->status = save(e, filename) == 0 ? "Saved" : "SAVE FAILED";
        else if (edit_key(e, key, terminal_rows() - 1)) e->status = "";
    }

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    terminal_clear();
    terminal_setcolor(vga_entry_color(ok ? VGA_COLOR_LIGHT_GREEN : VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(ok ? "File saved: " : "NOT saved: ");
    terminal_writestring(filename);
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

void editor_open(const char* filename) {
    editor_t* e = (editor_t*)(uintptr_t)pmm_alloc_pages(EDITOR_PAGES);
    if (!e) { terminal_writestring("Not enough memory for the editor\n"); return; }
    edit(e, filename);
    pmm_free_pages((uint64_t)(uintptr_t)e, EDITOR_PAGES);
}
