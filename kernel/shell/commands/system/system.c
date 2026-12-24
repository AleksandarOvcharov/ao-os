/* Kernel, memory, uptime and date information. */
#include "../commands_internal.h"

void cmd_kernel(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: kernel [--version | -v]\n");
        return;
    }
    
    if (strcmp(args, "--version") == 0 || strcmp(args, "-v") == 0) {
        kernel_print_full_info();
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Unknown option: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        terminal_writestring("Usage: kernel [--version | -v]\n");
    }
}

void cmd_mem(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t value_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t dim_color = vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);

    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Memory Information\n");
    terminal_writestring("========================================\n");

    /* Physical memory (from E820 + PMM) */
    terminal_setcolor(title_color);
    terminal_writestring("Physical Memory:\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Total RAM:   ");
    terminal_setcolor(value_color);
    print_size(pmm_get_total_memory());
    terminal_writestring("\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Free Pages:  ");
    terminal_setcolor(value_color);
    print_size(pmm_get_free_pages() * 4096);
    terminal_setcolor(dim_color);
    terminal_writestring("  (4 KB pages)\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Used Pages:  ");
    terminal_setcolor(value_color);
    print_size((pmm_get_total_pages() - pmm_get_free_pages()) * 4096);
    terminal_writestring("\n");

    /* Kernel heap */
    terminal_setcolor(title_color);
    terminal_writestring("Kernel Heap:\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Total Heap:  ");
    terminal_setcolor(value_color);
    print_size(HEAP_SIZE);
    terminal_writestring("\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Used:        ");
    terminal_setcolor(value_color);
    print_size(memory_get_used());
    terminal_writestring("\n");

    terminal_setcolor(label_color);
    terminal_writestring("  Free:        ");
    terminal_setcolor(value_color);
    print_size(memory_get_free());
    terminal_writestring("\n");

    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");

    terminal_setcolor(label_color);
}

void cmd_uptime(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t value_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    
    uint32_t ticks = timer_get_ticks();
    uint32_t seconds = ticks / TIMER_HZ;
    uint32_t minutes = seconds / 60;
    uint32_t hours = minutes / 60;
    uint32_t days = hours / 24;
    
    seconds %= 60;
    minutes %= 60;
    hours %= 24;
    
    terminal_setcolor(title_color);
    terminal_writestring("System Uptime: ");
    terminal_setcolor(value_color);
    
    if (days > 0) {
        print_uint32(days);
        terminal_writestring(days > 1 ? " days " : " day ");
    }
    if (hours > 0 || days > 0) {
        print_uint32(hours);
        terminal_writestring("h ");
    }
    if (minutes > 0 || hours > 0 || days > 0) {
        print_uint32(minutes);
        terminal_writestring("m ");
    }
    print_uint32(seconds);
    terminal_writestring("s");
    
    terminal_setcolor(label_color);
    terminal_writestring("\n");
}

// ═══════════════════════════════════════════════════════════════════
// date / time — read from CMOS RTC
// ═══════════════════════════════════════════════════════════════════

void print_2digit(uint8_t val) {
    terminal_putchar('0' + val / 10);
    terminal_putchar('0' + val % 10);
}

void cmd_date(void) {
    rtc_time_t t;
    rtc_read(&t);

    static const char* wday_names[] = {
        "???", "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static const char* month_names[] = {
        "???","Jan","Feb","Mar","Apr","May","Jun",
        "Jul","Aug","Sep","Oct","Nov","Dec"
    };

    uint8_t val = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t lbl = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    terminal_setcolor(val);
    if (t.weekday >= 1 && t.weekday <= 7)
        terminal_writestring(wday_names[t.weekday]);
    else
        terminal_writestring("???");

    terminal_setcolor(lbl);
    terminal_writestring(" ");

    terminal_setcolor(val);
    if (t.month >= 1 && t.month <= 12)
        terminal_writestring(month_names[t.month]);
    else
        terminal_writestring("???");

    terminal_writestring(" ");
    print_2digit(t.day);
    terminal_writestring(" ");
    print_uint32(t.year);
    terminal_writestring(" ");
    print_2digit(t.hour);
    terminal_putchar(':');
    print_2digit(t.minute);
    terminal_putchar(':');
    print_2digit(t.second);

    terminal_setcolor(lbl);
    terminal_writestring(" UTC\n");
}
