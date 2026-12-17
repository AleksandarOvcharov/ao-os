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

static char buf[FS_MAX_FILESIZE];

/* Copies src to dest. A file that fits in memory is read whole and written in
 * one step, so a failure leaves an old dest alone; it stays in buf, *size long,
 * and 1 is returned. A bigger one goes piece by piece and needs a dest that
 * does not exist yet (0). On failure -1, with *why saying what went wrong. */
static int copy_file(const char* src, const char* dest, const char** why, const char** subject, uint32_t* size_out) {
    *subject = dest;
    uint32_t size = 0;
    if (fs_read(src, buf, &size, sizeof(buf)) == 0) {
        *size_out = size;
        if (fs_create(dest, buf, size) == 0) return 1;
        *why = "Error: Could not create: ";
        return -1;
    }
    if (size <= sizeof(buf) || fs_read_at(src, 0, buf, 0) != 0) {   /* no such file */
        *subject = src;
        *why = "Error: Source not found: ";
        return -1;
    }
    if (fs_read_at(dest, 0, buf, 0) == 0) {
        *why = "Error: A file this big can only go to a new name: ";
        return -1;
    }
    if (fs_create(dest, "", 0) != 0) {
        *why = "Error: Could not create: ";
        return -1;
    }
    for (uint32_t at = 0; at < size;) {
        int n = fs_read_at(src, at, buf, sizeof(buf));
        if (n <= 0 || fs_write_at(dest, at, buf, (uint32_t)n) != 0) {
            fs_delete(dest);
            *why = "Error: Copy failed (disk full?): ";
            return -1;
        }
        at += (uint32_t)n;
    }
    return 0;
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

    const char* why;
    const char* subject;
    uint32_t size = 0;
    int small = copy_file(src, dest, &why, &subject, &size);
    if (small < 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring(why);
        terminal_writestring(subject);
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

    const char* why;
    const char* subject;
    uint32_t size = 0;
    int small = copy_file(src, dest, &why, &subject, &size);
    if (small < 0) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
        terminal_writestring(why);
        terminal_writestring(subject);
        terminal_writestring("\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }
    fs_delete(src);
    /* dest may have been another spelling of src ("A.TXT" for "a.txt"), and
     * then it just went away with it: write it again. A bigger file never gets
     * here with an existing dest, so that cannot happen to it. */
    if (small == 1 && fs_read_at(dest, 0, buf, 0) != 0 && fs_create(dest, buf, size) != 0) {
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

    if (shell_is_builtin(args)) {
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
        terminal_writestring(args);
        terminal_writestring(": shell built-in\n");
        terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
        return;
    }

    // Search filesystem for a matching program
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
