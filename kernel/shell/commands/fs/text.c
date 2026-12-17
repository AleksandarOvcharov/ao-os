/* Looking inside files: hexdump, wc, head. */
#include "../commands_internal.h"

// ═══════════════════════════════════════════════════════════════════
// hexdump — hex view of a file
// ═══════════════════════════════════════════════════════════════════

void cmd_hexdump(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: hexdump <filename>\n");
        return;
    }

    static char buf[4096];              /* a multiple of 16: every line is whole */
    int n = fs_read_at(args, 0, buf, sizeof(buf));
    if (n < 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: File not found: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    uint8_t off_color  = vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    uint8_t hex_color  = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t asc_color  = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t norm_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    /* One terminal_write per part of a line: a character at a time redraws the screen each time. */
    static const char hex[] = "0123456789ABCDEF";
    uint32_t total = 0;
    for (; n > 0; n = fs_read_at(args, total, buf, sizeof(buf))) {
        uint32_t size = (uint32_t)n;
        for (uint32_t off = 0; off < size; off += 16) {
            char part[64];
            size_t k = 0;
            for (int i = 28; i >= 0; i -= 4) part[k++] = hex[((total + off) >> i) & 0xF];
            part[k++] = ' '; part[k++] = ' ';
            terminal_setcolor(off_color);
            terminal_write(part, k);

            k = 0;
            for (int i = 0; i < 16; i++) {
                if (off + i < size) {
                    uint8_t b = (uint8_t)buf[off + i];
                    part[k++] = hex[b >> 4]; part[k++] = hex[b & 0x0F];
                } else {
                    part[k++] = ' '; part[k++] = ' ';
                }
                part[k++] = ' ';
                if (i == 7) part[k++] = ' ';
            }
            part[k++] = ' ';
            terminal_setcolor(hex_color);
            terminal_write(part, k);

            k = 0;
            part[k++] = '|';
            for (int i = 0; i < 16 && off + i < size; i++) {
                char c = buf[off + i];
                part[k++] = (c >= 32 && c < 127) ? c : '.';
            }
            part[k++] = '|';
            part[k++] = '\n';
            terminal_setcolor(asc_color);
            terminal_write(part, k);
        }
        total += size;
    }

    terminal_setcolor(norm_color);
    print_uint32(total);
    terminal_writestring(" bytes\n");
}

// ═══════════════════════════════════════════════════════════════════
// wc — word / line / character count
// ═══════════════════════════════════════════════════════════════════

void cmd_wc(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: wc <filename>\n");
        return;
    }

    static char buf[4096];
    int n = fs_read_at(args, 0, buf, sizeof(buf));
    if (n < 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: File not found: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    uint32_t lines = 0, words = 0, chars = 0;
    int in_word = 0;
    char last = '\n';
    for (; n > 0; n = fs_read_at(args, chars, buf, sizeof(buf))) {
        for (int i = 0; i < n; i++) {
            if (buf[i] == '\n') lines++;
            if (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t' || buf[i] == '\r') {
                in_word = 0;
            } else {
                if (!in_word) { words++; in_word = 1; }
            }
        }
        last = buf[n - 1];
        chars += (uint32_t)n;
    }
    if (last != '\n') lines++;  // count last line

    uint8_t val = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t lbl = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    terminal_setcolor(val);
    print_uint32(lines);
    terminal_setcolor(lbl);
    terminal_writestring(" lines  ");
    terminal_setcolor(val);
    print_uint32(words);
    terminal_setcolor(lbl);
    terminal_writestring(" words  ");
    terminal_setcolor(val);
    print_uint32(chars);
    terminal_setcolor(lbl);
    terminal_writestring(" chars  ");
    terminal_writestring(args);
    terminal_writestring("\n");
}

// ═══════════════════════════════════════════════════════════════════
// head — show first N lines (default 10)
// ═══════════════════════════════════════════════════════════════════

void cmd_head(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: head <filename> [lines]\n");
        return;
    }

    // Parse: filename [count]
    char filename[256];
    int i = 0;
    while (args[i] && args[i] != ' ' && i < 255) { filename[i] = args[i]; i++; }
    filename[i] = '\0';

    int max_lines = 10;
    if (args[i] == ' ') {
        i++;
        max_lines = 0;
        while (args[i] >= '0' && args[i] <= '9') {
            max_lines = max_lines * 10 + (args[i] - '0');
            i++;
        }
        if (max_lines == 0) max_lines = 10;
    }

    static char buf[4096];
    int n = fs_read_at(filename, 0, buf, sizeof(buf));
    if (n < 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: File not found: ");
        terminal_writestring(filename);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    int line_count = 0;
    uint32_t at = 0;
    char last = '\n';
    while (n > 0 && line_count < max_lines) {
        int j = 0;
        for (; j < n && line_count < max_lines; j++) {
            last = buf[j];
            if (last == '\n') line_count++;
        }
        terminal_write(buf, (size_t)j);
        at += (uint32_t)n;
        if (line_count < max_lines) n = fs_read_at(filename, at, buf, sizeof(buf));
    }
    if (last != '\n') terminal_putchar('\n');
}
