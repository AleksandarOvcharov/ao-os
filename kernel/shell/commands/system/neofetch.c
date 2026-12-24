/* neofetch: the system next to its name in big letters. */
#include "../commands_internal.h"
#include "smp.h"

void cmd_neofetch(void) {
    uint8_t art_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t lbl_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t val_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t sep_color = vga_entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);

    char cpu_vendor[13];
    cpu_get_vendor(cpu_vendor);

    uint32_t ticks = timer_get_ticks();
    uint32_t secs  = ticks / TIMER_HZ;
    uint32_t mins  = secs / 60;
    uint32_t hours = mins / 60;
    secs %= 60; mins %= 60;

    rtc_time_t t;
    rtc_read(&t);

    // Line 1: logo + user@ao-os
    terminal_setcolor(art_color);
    terminal_writestring("     _    ___     ___  ____    ");
    terminal_setcolor(val_color);
    terminal_writestring("root");
    terminal_setcolor(sep_color);
    terminal_writestring("@");
    terminal_setcolor(val_color);
    terminal_writestring("ao-os\n");

    // Line 2
    terminal_setcolor(art_color);
    terminal_writestring("    / \\  / _ \\   / _ \\/ ___|   ");
    terminal_setcolor(sep_color);
    terminal_writestring("---------------------\n");

    // Line 3: OS
    terminal_setcolor(art_color);
    terminal_writestring("   / _ \\| | | | | | | \\___ \\   ");
    terminal_setcolor(lbl_color);
    terminal_writestring("OS: ");
    terminal_setcolor(val_color);
    terminal_writestring("AO OS " KERNEL_VERSION_STRING " " KERNEL_CODENAME "\n");

    // Line 4: Arch
    terminal_setcolor(art_color);
    terminal_writestring("  / ___ \\ |_| | | |_| |___) |  ");
    terminal_setcolor(lbl_color);
    terminal_writestring("Arch: ");
    terminal_setcolor(val_color);
#if defined(__x86_64__) || defined(__LP64__)
    terminal_writestring("x86_64\n");
#else
    terminal_writestring("x86\n");
#endif

    // Line 5: CPU
    terminal_setcolor(art_color);
    terminal_writestring(" /_/   \\_\\___/   \\___/|____/   ");
    terminal_setcolor(lbl_color);
    terminal_writestring("CPU: ");
    terminal_setcolor(val_color);
    {
        const cpu_info_t* cpuinfo = cpu_get_info();
        const char* b = cpuinfo->brand;
        while (*b == ' ') b++;
        if (*b) terminal_writestring(b);
        else terminal_writestring(cpu_vendor);
        if (cpu_count > 1) { terminal_writestring(" x "); print_uint32((uint32_t)cpu_count); }
    }
    terminal_writestring("\n");

    // Line 6: Memory
    terminal_setcolor(art_color);
    terminal_writestring("                               ");
    terminal_setcolor(lbl_color);
    terminal_writestring("Mem: ");
    terminal_setcolor(val_color);
    print_size(memory_get_used());
    terminal_writestring(" / ");
    print_size(pmm_get_total_memory());
    terminal_writestring("\n");

    // Line 7: Uptime
    terminal_setcolor(art_color);
    terminal_writestring("                               ");
    terminal_setcolor(lbl_color);
    terminal_writestring("Uptime: ");
    terminal_setcolor(val_color);
    if (hours > 0) { print_uint32(hours); terminal_writestring("h "); }
    print_uint32(mins); terminal_writestring("m ");
    print_uint32(secs); terminal_writestring("s\n");

    // Line 8: Shell
    terminal_writestring("                               ");
    terminal_setcolor(lbl_color);
    terminal_writestring("Shell: ");
    terminal_setcolor(val_color);
    terminal_writestring("aosh\n");

    // Line 9: Time
    terminal_writestring("                               ");
    terminal_setcolor(lbl_color);
    terminal_writestring("Time: ");
    terminal_setcolor(val_color);
    print_2digit(t.hour);
    terminal_putchar(':');
    print_2digit(t.minute);
    terminal_putchar(':');
    print_2digit(t.second);
    terminal_writestring(" UTC\n");

    // Color palette bar
    terminal_writestring("                               ");
    for (int c = 0; c < 8; c++) {
        terminal_setcolor(vga_entry_color((enum vga_color)c, (enum vga_color)c));
        terminal_writestring("  ");
    }
    terminal_writestring("\n                               ");
    for (int c = 8; c < 16; c++) {
        terminal_setcolor(vga_entry_color((enum vga_color)c, (enum vga_color)c));
        terminal_writestring("  ");
    }
    terminal_writestring("\n");

    terminal_setcolor(lbl_color);
}
