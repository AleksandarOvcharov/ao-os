/* install: asks, runs the installer and loads the new disk. */
#include "commands_internal.h"

void cmd_install(void) {
    uint8_t warning_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    uint8_t normal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);

    if (aode_active()) {        /* nothing else may run while the disk is formatted */
        terminal_writestring("Leave the desktop first: aode exit\n");
        return;
    }
    
    terminal_setcolor(warning_color);
    terminal_writestring("\n");
    terminal_writestring("WARNING: This will erase all data on the disk!\n");
    terminal_writestring("\n");
    terminal_setcolor(normal_color);
    terminal_writestring("Are you sure you want to continue? (y/n): ");
    
    unsigned char key = 0;
    while (1) {
        key = keyboard_getchar();
        if (key == 'y' || key == 'Y') {
            terminal_writestring("y\n\n");
            break;
        } else if (key == 'n' || key == 'N') {
            terminal_writestring("n\n");
            terminal_writestring("Installation cancelled.\n");
            return;
        } else if (key == 0) {
            asm volatile("hlt");
        }
    }
    
    fs_lock();                  /* no program may touch the disk while it is formatted */
    int result = installer_run();
    
    // Reinitialize filesystem to reload from freshly formatted disk
    if (result == 0) {
        terminal_writestring("\nReinitializing filesystem...\n");
        fs_init();
        terminal_writestring("Filesystem reloaded.\n");
    }
    fs_unlock();
}
