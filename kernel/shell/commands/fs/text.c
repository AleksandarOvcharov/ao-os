/* Looking inside files: hexdump, wc, head. */
#include "../commands_internal.h"

// ═══════════════════════════════════════════════════════════════════
// hexdump — hex view of a file
// ═══════════════════════════════════════════════════════════════════

static void print_hex_byte(uint8_t b) {
    static const char hex[] = "0123456789ABCDEF";
    terminal_putchar(hex[b >> 4]);
    terminal_putchar(hex[b & 0x0F]);
}

static void print_hex32(uint32_t v) {
    for (int i = 28; i >= 0; i -= 4) {
        static const char hex[] = "0123456789ABCDEF";
        terminal_putchar(hex[(v >> i) & 0xF]);
    }
}

void cmd_hexdump(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: hexdump <filename>\n");
        return;
    }

    static char buf[FS_MAX_FILESIZE];
    uint32_t size;
    if (fs_read(args, buf, &size, sizeof(buf)) != 0) {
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

    for (uint32_t off = 0; off < size; off += 16) {
        // Offset
        terminal_setcolor(off_color);
        print_hex32(off);
        terminal_writestring("  ");

        // Hex bytes
        terminal_setcolor(hex_color);
        for (int i = 0; i < 16; i++) {
            if (off + i < size) {
                print_hex_byte((uint8_t)buf[off + i]);
            } else {
                terminal_writestring("  ");
            }
            terminal_putchar(' ');
            if (i == 7) terminal_putchar(' ');
        }

        terminal_writestring(" ");

        // ASCII
        terminal_setcolor(asc_color);
        terminal_putchar('|');
        for (int i = 0; i < 16; i++) {
            if (off + i < size) {
                char c = buf[off + i];
                terminal_putchar((c >= 32 && c < 127) ? c : '.');
            }
        }
        terminal_putchar('|');
        terminal_writestring("\n");
    }

    terminal_setcolor(norm_color);
    print_uint32(size);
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

    static char buf[FS_MAX_FILESIZE];
    uint32_t size;
    if (fs_read(args, buf, &size, sizeof(buf)) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: File not found: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    uint32_t lines = 0, words = 0, chars = size;
    int in_word = 0;

    for (uint32_t i = 0; i < size; i++) {
        if (buf[i] == '\n') lines++;
        if (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\t' || buf[i] == '\r') {
            in_word = 0;
        } else {
            if (!in_word) { words++; in_word = 1; }
        }
    }
    if (size > 0 && buf[size - 1] != '\n') lines++;  // count last line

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

    static char buf[FS_MAX_FILESIZE];
    uint32_t size;
    if (fs_read(filename, buf, &size, sizeof(buf)) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: File not found: ");
        terminal_writestring(filename);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    int line_count = 0;
    for (uint32_t j = 0; j < size && line_count < max_lines; j++) {
        terminal_putchar(buf[j]);
        if (buf[j] == '\n') line_count++;
    }
    if (size > 0 && buf[size - 1] != '\n') terminal_putchar('\n');
}
