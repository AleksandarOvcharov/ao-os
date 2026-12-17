/* Directories: mkdir, rmdir, cd, pwd, tree. */
#include "../commands_internal.h"

void cmd_mkdir(const char* args) {
    if (!args || args[0] == '\0') {
        terminal_writestring("Usage: mkdir <dirname>\n");
        return;
    }
    
    if (fs_mkdir(args) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("Directory created: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: Could not create directory\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    }
}

void cmd_rmdir(const char* args) {
    if (!args || args[0] == '\0') {
        terminal_writestring("Usage: rmdir <dirname>\n");
        return;
    }
    
    if (fs_rmdir(args) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("Directory removed: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: Directory not found or not empty\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    }
}

void cmd_cd(const char* args) {
    if (!args || args[0] == '\0') {
        terminal_writestring("Usage: cd <dirname>\n");
        return;
    }
    
    if (fs_chdir(args) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("Changed directory to: ");
        terminal_writestring(fs_getcwd());
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Failed to change directory\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    }
}

void cmd_pwd(void) {
    uint8_t path_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(path_color);
    terminal_writestring(fs_getcwd());
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

/* Lists the current directory. */
static void tree_print_dir(int depth) {
    fs_file_info_t* files;
    int count;

    if (fs_list(&files, &count) != 0) return;

    uint8_t dir_color  = vga_entry_color(VGA_COLOR_LIGHT_BLUE,  VGA_COLOR_BLACK);
    uint8_t file_color = vga_entry_color(VGA_COLOR_LIGHT_GREY,  VGA_COLOR_BLACK);
    uint8_t size_color = vga_entry_color(VGA_COLOR_DARK_GREY,   VGA_COLOR_BLACK);

    for (int i = 0; i < count; i++) {
        if (!files[i].used) continue;
        if (strcmp(files[i].name, ".") == 0 || strcmp(files[i].name, "..") == 0) continue;

        // Indent
        for (int d = 0; d < depth; d++) terminal_writestring("  ");
        terminal_writestring("|-- ");

        if (files[i].is_directory) {
            terminal_setcolor(dir_color);
            terminal_writestring("[");
            terminal_writestring(files[i].name);
            terminal_writestring("]\n");
            terminal_setcolor(file_color);
            // Recurse (max depth 4 to avoid infinite loops)
            if (depth < 4 && fs_chdir(files[i].name) == 0) {
                tree_print_dir(depth + 1);
                fs_chdir("..");
                /* The list is shared and now holds the subdirectory's. */
                if (fs_list(&files, &count) != 0) return;
            }
        } else {
            terminal_setcolor(file_color);
            terminal_writestring(files[i].name);
            terminal_setcolor(size_color);
            terminal_writestring(" (");
            print_uint32(files[i].size);
            terminal_writestring("B)\n");
        }
    }
    terminal_setcolor(file_color);
}

void cmd_tree(void) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    terminal_setcolor(title_color);
    terminal_writestring(fs_getcwd());
    terminal_writestring("\n");
    tree_print_dir(0);
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}
