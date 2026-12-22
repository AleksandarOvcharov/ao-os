/* Volumes: checkfs, mount, umount, mounts, diskinfo, install. */
#include "../commands_internal.h"

void cmd_checkfs(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t value_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Filesystem Information\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(label_color);
    terminal_writestring("Current filesystem: ");
    terminal_setcolor(value_color);
    terminal_writestring(fs_get_type());
    terminal_writestring("\n");
    
    terminal_setcolor(label_color);
    terminal_writestring("Status: ");
    terminal_setcolor(value_color);
    
    const char* fs_type = fs_get_type();
    if (strncmp(fs_type, "FAT", 3) == 0) {
        terminal_writestring("Persistent storage (disk-backed)\n");
    } else {
        terminal_writestring("Volatile storage (RAM-backed)\n");
    }
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    
    terminal_setcolor(label_color);
}

void cmd_mount(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: mount <proc|dev|ramfs|root> <path>\n");
        return;
    }
    char type[32];
    char path[64];
    int i = 0, j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(type) - 1) type[j++] = args[i++];
    type[j] = '\0';
    while (args[i] == ' ') i++;
    j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(path) - 1) path[j++] = args[i++];
    path[j] = '\0';

    if (!type[0] || !path[0]) {
        terminal_writestring("Usage: mount <proc|dev|ramfs|root> <path>\n");
        return;
    }
    if (fs_mount(type, path) == 0) {
        terminal_writestring("Mounted ");
        terminal_writestring(type);
        terminal_writestring(" at ");
        terminal_writestring(path);
        terminal_writestring("\n");
    } else {
        terminal_writestring("mount failed\n");
    }
}

void cmd_umount(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: umount <path>\n");
        return;
    }
    if (fs_umount(args) == 0) {
        terminal_writestring("Unmounted ");
        terminal_writestring(args);
        terminal_writestring("\n");
    } else {
        terminal_writestring("umount failed\n");
    }
}

void cmd_mounts(void) {
    char buffer[1024];
    uint32_t size = 0;
    if (fs_mounts(buffer, &size, sizeof(buffer)) == 0) {
        terminal_writestring(buffer);
    } else {
        terminal_writestring("Failed to list mounts\n");
    }
}

void cmd_diskinfo(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t value_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    terminal_writestring("  Disk Information\n");
    terminal_writestring("========================================\n");
    
    terminal_setcolor(label_color);
    terminal_writestring("ATA Controller: ");
    
    if (ata_is_available()) {
        terminal_setcolor(value_color);
        terminal_writestring("Primary (0x1F0)\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Status:         ");
        terminal_setcolor(value_color);
        terminal_writestring("Available\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Mode:           ");
        terminal_setcolor(value_color);
        terminal_writestring("PIO\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Addressing:     ");
        terminal_setcolor(value_color);
        terminal_writestring("LBA28\n");
    } else {
        terminal_setcolor(error_color);
        terminal_writestring("Not detected\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Status:         ");
        terminal_setcolor(error_color);
        terminal_writestring("Unavailable\n");
    }
    
    terminal_setcolor(title_color);
    terminal_writestring("========================================\n");
    
    terminal_setcolor(label_color);
}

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
