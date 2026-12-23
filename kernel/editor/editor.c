#include "editor.h"
#include "vga.h"
#include "keyboard.h"
#include "fs.h"
#include "string.h"
#include "cp1251.h"
#include "pmm.h"
#include "process.h"

#define KEY_ESC 27
#define KEY_BACKSPACE 8
#define KEY_ENTER 10
#define KEY_CTRL_S 19

typedef struct {
    int cursor;
    int is_utf8;                    /* the file was UTF-8, and is saved like that */
    int current_line, current_col;
    char status_message[40];
    char buffer[EDITOR_BUFFER_SIZE];
} editor_t;

#define EDITOR_PAGES ((sizeof(editor_t) + PAGE_SIZE - 1) / PAGE_SIZE)

static void update_line_col(editor_t* e) {
    e->current_line = 1;
    e->current_col = 1;
    
    for (int i = 0; i < e->cursor; i++) {
        if (e->buffer[i] == '\n') {
            e->current_line++;
            e->current_col = 1;
        } else {
            e->current_col++;
        }
    }
}

static void draw_status_bar(const editor_t* e, const char* filename, int saved) {
    int row = terminal_rows() - 1, cols = terminal_cols();
    uint8_t status_color = vga_entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY);
    
    // Clear the status bar line (the last row)
    for (int i = 0; i < cols; i++) {
        terminal_put_cell(row, i, ' ', status_color);
    }
    
    // Write filename
    int pos = 1;
    for (int i = 0; filename[i] && pos < 30; i++) {
        terminal_put_cell(row, pos, filename[i], status_color);
        pos++;
    }
    
    // Write status message if present
    if (e->status_message[0] != '\0') {
        terminal_put_cell(row, pos++, ' ', status_color);
        terminal_put_cell(row, pos++, '-', status_color);
        terminal_put_cell(row, pos++, ' ', status_color);
        for (int i = 0; e->status_message[i] && pos < 50; i++) {
            terminal_put_cell(row, pos, e->status_message[i], status_color);
            pos++;
        }
    }
    
    // Build info string
    char info[80];
    char* ptr = info;
    
    *ptr++ = 'L';
    *ptr++ = 'n';
    *ptr++ = ':';
    
    int line = e->current_line;
    char line_str[8];
    int idx = 0;
    if (line == 0) {
        line_str[idx++] = '0';
    } else {
        char temp[8];
        int t = 0;
        while (line > 0) {
            temp[t++] = '0' + (line % 10);
            line /= 10;
        }
        while (t > 0) {
            line_str[idx++] = temp[--t];
        }
    }
    line_str[idx] = '\0';
    for (int i = 0; line_str[i]; i++) *ptr++ = line_str[i];
    
    *ptr++ = ',';
    *ptr++ = 'C';
    *ptr++ = ':';
    
    int col_num = e->current_col;
    char col_str[8];
    idx = 0;
    if (col_num == 0) {
        col_str[idx++] = '0';
    } else {
        char temp[8];
        int t = 0;
        while (col_num > 0) {
            temp[t++] = '0' + (col_num % 10);
            col_num /= 10;
        }
        while (t > 0) {
            col_str[idx++] = temp[--t];
        }
    }
    col_str[idx] = '\0';
    for (int i = 0; col_str[i]; i++) *ptr++ = col_str[i];
    
    *ptr++ = ' ';
    *ptr++ = '|';
    *ptr++ = ' ';
    
    int chars = e->cursor;
    char chars_str[8];
    idx = 0;
    if (chars == 0) {
        chars_str[idx++] = '0';
    } else {
        char temp[8];
        int t = 0;
        while (chars > 0) {
            temp[t++] = '0' + (chars % 10);
            chars /= 10;
        }
        while (t > 0) {
            chars_str[idx++] = temp[--t];
        }
    }
    chars_str[idx] = '\0';
    for (int i = 0; chars_str[i]; i++) *ptr++ = chars_str[i];
    
    *ptr++ = '/';
    
    int max = EDITOR_BUFFER_SIZE - 1;
    char max_str[8];
    idx = 0;
    if (max == 0) {
        max_str[idx++] = '0';
    } else {
        char temp[8];
        int t = 0;
        while (max > 0) {
            temp[t++] = '0' + (max % 10);
            max /= 10;
        }
        while (t > 0) {
            max_str[idx++] = temp[--t];
        }
    }
    max_str[idx] = '\0';
    for (int i = 0; max_str[i]; i++) *ptr++ = max_str[i];
    
    *ptr++ = ' ';
    *ptr++ = '|';
    *ptr++ = ' ';
    *ptr++ = 'E';
    *ptr++ = 'S';
    *ptr++ = 'C';
    *ptr++ = ':';
    *ptr++ = 'E';
    *ptr++ = 'x';
    *ptr++ = 'i';
    *ptr++ = 't';
    *ptr++ = ' ';
    *ptr++ = 'C';
    *ptr++ = 't';
    *ptr++ = 'r';
    *ptr++ = 'l';
    *ptr++ = '+';
    *ptr++ = 'S';
    *ptr++ = ':';
    *ptr++ = 'S';
    *ptr++ = 'a';
    *ptr++ = 'v';
    *ptr++ = 'e';
    
    if (saved) {
        *ptr++ = ' ';
        *ptr++ = '[';
        *ptr++ = 'S';
        *ptr++ = 'A';
        *ptr++ = 'V';
        *ptr++ = 'E';
        *ptr++ = 'D';
        *ptr++ = ']';
    }
    
    *ptr = '\0';
    
    // Write info string at right side of status bar
    int info_len = ptr - info;
    int start_pos = cols - info_len;
    for (int i = 0; i < info_len; i++) {
        terminal_put_cell(row, start_pos + i, info[i], status_color);
    }
}

static int save(const editor_t* e, const char* filename) {
    if (!e->is_utf8) return fs_create(filename, e->buffer, e->cursor);
    uint32_t size = (uint32_t)cp1251_to_utf8(e->buffer, e->cursor, 0);
    uint64_t pages = size / PAGE_SIZE + 1;
    char* text = (char*)(uintptr_t)pmm_alloc_pages(pages);
    if (!text) return -1;
    cp1251_to_utf8(e->buffer, e->cursor, text);
    int r = fs_create(filename, text, size);
    pmm_free_pages((uint64_t)(uintptr_t)text, pages);
    return r;
}

static void edit(editor_t* e, const char* filename) {
    memset(e, 0, sizeof *e);
    
    uint32_t size = UINT32_MAX;        /* left alone when there is no such file */
    if (fs_read(filename, e->buffer, &size, EDITOR_BUFFER_SIZE - 1) == 0) {
        int length = utf8_to_cp1251(e->buffer, (int)size, 0);
        e->cursor = length < 0 ? (int)size : length;
        e->is_utf8 = e->cursor != (int)size;
        memset(e->buffer + e->cursor, 0, size - (uint32_t)e->cursor);
        const char* msg = "Loaded";
        for (int i = 0; msg[i]; i++) {
            e->status_message[i] = msg[i];
        }
    } else if (size != UINT32_MAX) {
        /* Editing it as an empty file would save over it. */
        terminal_writestring("Cannot open: file is too large or unreadable\n");
        return;
    } else {
        const char* msg = "New file";
        for (int i = 0; msg[i]; i++) {
            e->status_message[i] = msg[i];
        }
    }
    
    terminal_clear();
    
    uint8_t text_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    terminal_setcolor(text_color);
    
    update_line_col(e);
    
    terminal_write(e->buffer, (size_t)e->cursor);
    
    draw_status_bar(e, filename, 0);
    
    int editing = 1;
    int saved_indicator = 0;
    int save_failed = 0;               /* Esc was refused once */
    int last_line = e->current_line;
    int last_col = e->current_col;
    int last_cursor = e->cursor;
    while (editing) {
        unsigned char key = keyboard_getchar();
        
        if (key == 0) {
            process_idle();
            continue;
        }
        
        if (key == KEY_PAGEUP) {
            terminal_scroll_up();
            draw_status_bar(e, filename, saved_indicator);
            continue;
        }
        
        if (key == KEY_PAGEDOWN) {
            terminal_scroll_down();
            draw_status_bar(e, filename, saved_indicator);
            continue;
        }
        
        if (key != KEY_ESC) save_failed = 0;

        if (key == KEY_CTRL_S) {
            saved_indicator = save(e, filename) == 0;
            const char* msg = saved_indicator ? "Saved" : "SAVE FAILED";
            memset(e->status_message, 0, sizeof(e->status_message));
            for (int i = 0; msg[i]; i++) {
                e->status_message[i] = msg[i];
            }
            draw_status_bar(e, filename, saved_indicator);
            continue;
        }
        
        if (key == KEY_ESC) {
            int ok = save(e, filename) == 0;
            if (!ok && !save_failed) {     /* stay, so the text is not lost unnoticed */
                save_failed = 1;
                memset(e->status_message, 0, sizeof(e->status_message));
                const char* msg = "SAVE FAILED, Esc again";
                for (int i = 0; msg[i]; i++) e->status_message[i] = msg[i];
                draw_status_bar(e, filename, 0);
                continue;
            }
            
            terminal_writestring("\n\n");
            uint8_t color = vga_entry_color(ok ? VGA_COLOR_LIGHT_GREEN : VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
            terminal_setcolor(color);
            terminal_writestring(ok ? "File saved: " : "NOT saved: ");
            terminal_writestring(filename);
            terminal_writestring("\n");
            
            editing = 0;
        } else if (key == KEY_BACKSPACE) {
            if (e->cursor > 0) {
                e->cursor--;
                e->buffer[e->cursor] = '\0';
                terminal_backspace();
                update_line_col(e);
                saved_indicator = 0;
                memset(e->status_message, 0, sizeof(e->status_message));
                if (e->current_line != last_line || e->current_col != last_col || e->cursor != last_cursor) {
                    draw_status_bar(e, filename, saved_indicator);
                    last_line = e->current_line;
                    last_col = e->current_col;
                    last_cursor = e->cursor;
                }
            }
        } else if (key == KEY_ENTER) {
            if (e->cursor < EDITOR_BUFFER_SIZE - 1) {
                e->buffer[e->cursor++] = '\n';
                terminal_putchar('\n');
                update_line_col(e);
                saved_indicator = 0;
                memset(e->status_message, 0, sizeof(e->status_message));
                if (e->current_line != last_line || e->current_col != last_col || e->cursor != last_cursor) {
                    draw_status_bar(e, filename, saved_indicator);
                    last_line = e->current_line;
                    last_col = e->current_col;
                    last_cursor = e->cursor;
                }
            }
        } else if (cp1251_is_text(key)) {
            if (e->cursor < EDITOR_BUFFER_SIZE - 1) {
                e->buffer[e->cursor++] = key;
                terminal_putchar(key);
                update_line_col(e);
                saved_indicator = 0;
                memset(e->status_message, 0, sizeof(e->status_message));
                if (e->current_line != last_line || e->current_col != last_col || e->cursor != last_cursor) {
                    draw_status_bar(e, filename, saved_indicator);
                    last_line = e->current_line;
                    last_col = e->current_col;
                    last_cursor = e->cursor;
                }
            }
        }
    }
    
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    terminal_setcolor(normal_color);
}

void editor_open(const char* filename) {
    editor_t* e = (editor_t*)(uintptr_t)pmm_alloc_pages(EDITOR_PAGES);
    if (!e) { terminal_writestring("Not enough memory for the editor\n"); return; }
    edit(e, filename);
    pmm_free_pages((uint64_t)(uintptr_t)e, EDITOR_PAGES);
}
