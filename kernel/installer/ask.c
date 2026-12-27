/* The installer's questions in the terminal: "install text", and where there is no graphics mode. */
#include "installer_internal.h"
#include "keyboard.h"
#include "commands.h"
#include "smp.h"

static unsigned char choose(char from, char to) {
    for (;;) {
        int c = keyboard_getchar();
        if (c >= from && c <= to) { terminal_putchar((char)c); terminal_writestring("\n"); return (unsigned char)c; }
        cpu_halt();
    }
}

static int yes(const char* question) {
    terminal_writestring(question);
    terminal_writestring(" (y/n): ");
    for (;;) {
        int c = keyboard_getchar() | 0x20;            /* lower case */
        if (c == 'y' || c == 'n') { terminal_putchar((char)c); terminal_writestring("\n"); return c == 'y'; }
        cpu_halt();
    }
}

static void print_size(uint32_t sectors, const char* after) {
    print_uint32(sectors / 2048);
    terminal_writestring(" MB");
    terminal_writestring(after);
}

static const install_place_t* choose_place(const install_place_t* places, int n) {
    if (n == 1) return places;
    terminal_writestring("\nWhere to?\n  1. The disk AO OS started from\n");
    for (int i = 1; i < n; i++) {
        const install_place_t* p = &places[i];
        terminal_writestring("  "); terminal_putchar((char)('1' + i));
        terminal_writestring(p->how == INSTALL_FREE_SPACE ? ". Free space on this computer's internal storage (" : ". This computer's internal storage (");
        terminal_writestring(p->disk == DISK_MMC ? "eMMC, " : p->disk == DISK_NVME ? "NVMe, " : "SATA, ");
        if (p->how == INSTALL_FREE_SPACE) print_size(p->sectors, "). What else is on it stays\n");
        else print_size(p->disk_sectors, "). Windows or any other system on it is ERASED\n");
    }
    terminal_writestring("Selection [1-"); terminal_putchar((char)('0' + n)); terminal_writestring("]: ");
    return &places[choose('1', (char)('0' + n)) - '1'];
}

static void told(int stage) {
    terminal_writestring(stage == INSTALL_BOOT ? "Copying the boot area...\n" : stage == INSTALL_FORMAT ? "Writing the filesystem...\n" :
                         stage == INSTALL_FILES ? "Copying the system files...\n" : stage == INSTALL_FINISH ? "Writing the settings...\n" :
                         "Installation complete. Rebooting in 3 seconds...\n");
}

void installer_ask(void) {
    static const char* const names[INSTALL_KINDS] = { "FAT12", "FAT16", "FAT32", "ext4" };
    install_place_t places[INSTALL_MOST];
    terminal_writestring("\n================ AO OS Installer ================\n");
    int n = installer_places(places);
    if (n == 0) { terminal_writestring("ERROR: AO OS did not start from a disk it can write to\n"); return; }
    const install_place_t* p = choose_place(places, n);
    terminal_writestring(p->how == INSTALL_FREE_SPACE ? "Installing on: free space of the " : "Installing on: the ");
    terminal_writestring(p->name); terminal_writestring(", ");
    print_size(p->sectors, "\n");

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(p->how == INSTALL_FREE_SPACE ? "WARNING: This changes the partition table. Have a copy of what matters on this disk!\n" :
                         p->how == INSTALL_HERE && p->start ? "WARNING: This will erase all data of AO OS!\n" : "WARNING: This will erase all data on this disk!\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    if (!yes("Are you sure you want to continue?")) { terminal_writestring("Installation cancelled.\n"); return; }

    terminal_writestring("\nChoose filesystem:\n"
                         "  1. FAT12 (compatibility)\n"
                         "  2. FAT16 (recommended)\n"
                         "  3. FAT32 (large volumes)\n"
                         "  4. ext4 (files survive a power cut; Linux's filesystem)\n"
                         "Selection [1-4]: ");
    int kind = choose('1', '4') - '1', large = (p->too_large >> kind) & 1;
    if (!(p->fits >> kind & 1)) {
        terminal_writestring(large ? "ERROR: Disk is too large for " : "ERROR: Disk is too small for ");
        terminal_writestring(names[kind]);
        terminal_writestring(large ? " - choose FAT32\n" : "\n");
        return;
    }
    if (installer_run(p, kind, yes("Start the desktop at boot?"), told) != INSTALLER_OK) terminal_writestring("ERROR: AO OS was not installed\n");
}
