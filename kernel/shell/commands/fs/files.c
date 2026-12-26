/* File contents: ls, cat, write, rm, touch, edit. */
#include "../commands_internal.h"
#include "cp1251.h"

/* The caller holds the filesystem: the list is shared. */
void cmd_ls(const char* args) {
    fs_file_info_t* files;
    int count;
    char back[FS_MAX_FILENAME];
    strcpy(back, fs_getcwd());

    if (*args && fs_chdir(args) != 0) {
        terminal_writestring("Error: No such folder: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        return;
    }
    int failed = fs_list(&files, &count);
    if (*args) fs_chdir(back);
    if (failed) {
        terminal_writestring("Failed to list files\n");
        return;
    }
    
    if (count == 0) {
        terminal_writestring("No files found\n");
        return;
    }
    
    uint8_t dir_color = vga_entry_color(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK);
    uint8_t file_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t size_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    
    for (int i = 0; i < count && i < 224; i++) {
        if (!files[i].used) continue;
        
        if (files[i].is_directory) {
            terminal_setcolor(dir_color);
            terminal_writestring("[DIR] ");
            terminal_writestring(files[i].name);
            terminal_writestring("\n");
        } else {
            terminal_setcolor(file_color);
            terminal_writestring(files[i].name);
            
            terminal_setcolor(size_color);
            terminal_writestring(" (");
            print_uint32(files[i].size);
            terminal_writestring(" bytes)\n");
        }
    }
    
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

void cmd_cat(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: cat <filename>\n");
        return;
    }
    
    static char chunk[4096];               /* a file of any size, a piece at a time */
    int n = fs_read_at(args, 0, chunk, sizeof(chunk));
    if (n >= 0) {
        uint32_t offset = 0;
        for (; n > 0; n = fs_read_at(args, offset, chunk, sizeof(chunk))) {
            int cut = utf8_unfinished(chunk, n);
            if (cut == n || !utf8_ok(chunk, n - cut)) cut = 0;
            int mark = !offset && n >= 3 && memcmp(chunk, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;        /* which some editors put in front */
            if (utf8_ok(chunk, n - cut)) terminal_write(chunk + mark, (size_t)(n - cut - mark));
            else for (int i = 0; i < n; i++) {              /* a file from before UTF-8 */
                char text[UTF8_MAX];
                terminal_write(text, (size_t)cp1251_to_utf8(chunk + i, 1, text));
            }
            offset += (uint32_t)(n - cut);
        }
        terminal_writestring("\n");
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: File not found: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    }
}

void cmd_write(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: write <filename> <content>\n");
        return;
    }
    
    char filename[FS_MAX_FILENAME];
    int i = 0, j = 0;
    
    while (args[i] && args[i] != ' ' && j < FS_MAX_FILENAME - 1) {
        filename[j++] = args[i++];
    }
    filename[j] = '\0';
    
    while (args[i] == ' ') i++;
    
    if (!args[i]) {
        terminal_writestring("Usage: write <filename> <content>\n");
        return;
    }
    
    const char* content = &args[i];
    uint32_t size = strlen(content);
    
    if (size > FS_MAX_FILESIZE) {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: Content too large (max 16 KiB)\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
        return;
    }
    
    if (is_system_file(filename)) return;
    if (fs_create(filename, content, size) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("File written: ");
        terminal_writestring(filename);
        terminal_writestring("\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: Could not write file (filesystem full?)\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    }
}

void cmd_rm(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: rm <filename>\n");
        return;
    }
    
    if (is_system_file(args)) return;
    if (fs_delete(args) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("File removed: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: File not found: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    }
}

void cmd_touch(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: touch <filename>\n");
        return;
    }
    
    if (is_system_file(args)) return;
    if (fs_create(args, "", 0) == 0) {
        uint8_t success_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
        terminal_setcolor(success_color);
        terminal_writestring("File created: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Error: Cannot create file\n");
        uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
        terminal_setcolor(label_color);
    }
}

void cmd_edit(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: edit <filename>\n");
        return;
    }
    
    editor_open(args);
}
