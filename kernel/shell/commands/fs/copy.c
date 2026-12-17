/* cp, mv, rename and which. */
#include "../commands_internal.h"

// Helper: split "src dest" into two tokens
static int split_two_args(const char* args, char* a, int alen, char* b, int blen) {
    int i = 0, j = 0;
    while (args[i] && args[i] != ' ' && j < alen - 1) a[j++] = args[i++];
    a[j] = '\0';
    while (args[i] == ' ') i++;
    j = 0;
    while (args[i] && j < blen - 1) b[j++] = args[i++];
    b[j] = '\0';
    return (a[0] && b[0]) ? 0 : -1;
}

void cmd_cp(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: cp <src> <dest>\n");
        return;
    }

    char src[FS_MAX_FILENAME], dest[FS_MAX_FILENAME];
    if (split_two_args(args, src, FS_MAX_FILENAME, dest, FS_MAX_FILENAME) != 0) {
        terminal_writestring("Usage: cp <src> <dest>\n");
        return;
    }

    static char buf[FS_MAX_FILESIZE];
    uint32_t size;
    if (fs_read(src, buf, &size, sizeof(buf)) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: Source not found: ");
        terminal_writestring(src);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }
    if (fs_create(dest, buf, size) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: Could not create: ");
        terminal_writestring(dest);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
    terminal_writestring(src);
    terminal_writestring(" -> ");
    terminal_writestring(dest);
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

void cmd_mv(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: mv <src> <dest>\n");
        return;
    }

    char src[FS_MAX_FILENAME], dest[FS_MAX_FILENAME];
    if (split_two_args(args, src, FS_MAX_FILENAME, dest, FS_MAX_FILENAME) != 0) {
        terminal_writestring("Usage: mv <src> <dest>\n");
        return;
    }

    static char buf[FS_MAX_FILESIZE];
    uint32_t size;
    if (fs_read(src, buf, &size, sizeof(buf)) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: Source not found: ");
        terminal_writestring(src);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }
    if (fs_create(dest, buf, size) != 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring("Error: Could not create: ");
        terminal_writestring(dest);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }
    fs_delete(src);
    /* dest may have been another spelling of src ("A.TXT" for "a.txt"), and
     * then it just went away with it: write it again. */
    if (fs_read(dest, buf, &size, sizeof(buf)) != 0 && fs_create(dest, buf, size) != 0) {
        terminal_writestring("Error: Could not write the destination\n");
        return;
    }
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
    terminal_writestring(src);
    terminal_writestring(" => ");
    terminal_writestring(dest);
    terminal_writestring("\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}

void cmd_rename(const char* args) {
    // rename is just mv
    cmd_mv(args);
}

void cmd_which(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: which <name>\n");
        return;
    }

    // Built-in commands list
    static const char* builtins[] = {
        "help","clear","echo","about","kernel","sysinfo","diskinfo",
        "sconsole","checkfs","install","ls","cat","edit","write","rm",
        "touch","mkdir","rmdir","cd","pwd","mem","uptime","color",
        "reboot","shutdown","cp","mv","rename","which","tree",
        "date","hexdump","wc","head","sleep","history","neofetch","calc",
        "ps","kill","divan", 0
    };

    for (int i = 0; builtins[i]; i++) {
        if (strcmp(builtins[i], args) == 0) {
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
            terminal_writestring(args);
            terminal_writestring(": shell built-in\n");
            terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
            return;
        }
    }

    // Search filesystem for a matching .bin or .aob
    fs_file_info_t* files;
    int count;
    if (fs_list(&files, &count) == 0) {
        for (int i = 0; i < count; i++) {
            if (!files[i].used || files[i].is_directory) continue;
            if (strcmp(files[i].name, args) == 0) {
                terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
                terminal_writestring(files[i].name);
                terminal_writestring(": executable on disk\n");
                terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
                return;
            }
        }
    }

    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(args);
    terminal_writestring(": not found\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
}
