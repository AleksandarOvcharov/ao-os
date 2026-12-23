/* Tab: completes the name of a command, a program or a file */
#include "shell_internal.h"
#include "fs.h"

typedef struct {
    const char* typed;
    int len;
    int listing;                                /* print the names that fit instead of collecting them */
    int count, common;                          /* how many fit, and how much of name they share */
    int is_dir;
    char name[FS_MAX_FILENAME];
} match_t;

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* How many characters a and b have in common at the start; case does not count, as on the disk. */
static int same(const char* a, const char* b, int max) {
    int n = 0;
    while (n < max && a[n] && lower(a[n]) == lower(b[n])) n++;
    return n;
}

static void offer(match_t* m, const char* name, int is_dir) {
    if (same(name, m->typed, m->len) < m->len) return;
    if (m->listing) {
        terminal_writestring(name);
        terminal_writestring(is_dir ? "/  " : "  ");
    } else if (m->count++ == 0) {
        strcpy(m->name, name);
        m->common = (int)strlen(name);
        m->is_dir = is_dir;
    } else {
        m->common = same(m->name, name, m->common);
    }
}

static int is_program(const char* name) {
    size_t n = strlen(name);
    return n > 4 && same(name + n - 4, ".aob", 4) == 4;
}

/* dir: "" for the current one. */
static void offer_files(match_t* m, const char* dir, int programs) {
    char back[FS_MAX_FILENAME];
    fs_file_info_t* files;
    int count;
    fs_lock();                                  /* nobody else may see the other directory, or change the list */
    fs_cwd_into(back, sizeof back);
    if (!dir[0] || fs_chdir(dir) == 0) {
        if (fs_list(&files, &count) == 0)
            for (int i = 0; i < count; i++) {
                const char* name = files[i].name;
                if (!files[i].used || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
                if (!programs || (!files[i].is_directory && is_program(name))) offer(m, name, files[i].is_directory);
            }
        if (dir[0]) fs_chdir(back);
    }
    fs_unlock();
}

static void offer_all(match_t* m, const char* dir, int command) {
    const char* name;
    for (int i = 0; command && (name = shell_builtin(i)) != 0; i++) offer(m, name, 0);
    offer_files(m, dir, command);
}

void shell_complete(void) {
    char dir[MAX_COMMAND_LENGTH], typed[MAX_COMMAND_LENGTH];
    int end = line_cursor(), start = end, base, before;
    while (start > 0 && command_buffer[start - 1] != ' ' && command_buffer[start - 1] != '|') start--;
    for (base = end; base > start && command_buffer[base - 1] != '/'; base--) { }
    for (before = start; before > 0 && command_buffer[before - 1] == ' '; before--) { }
    int command = base == start && (before == 0 || command_buffer[before - 1] == '|');

    int n = base - start;
    memcpy(dir, command_buffer + start, (size_t)n);
    if (n > 1) n--;                             /* the last '/', unless it is the root */
    dir[n] = '\0';
    memcpy(typed, command_buffer + base, (size_t)(end - base));
    typed[end - base] = '\0';

    match_t m = { .typed = typed, .len = end - base };
    offer_all(&m, dir, command);
    if (m.count == 1 || m.common > m.len) {
        line_erase(m.len);
        for (int i = 0; i < m.common; i++) line_insert(m.name[i]);
        if (m.count == 1) line_insert(m.is_dir ? '/' : ' ');
    } else if (m.count) {                       /* nothing to add: show what there is, and the line again */
        line_end();
        terminal_writestring("\n");
        m.listing = 1;
        offer_all(&m, dir, command);
        terminal_writestring("\n");
        shell_print_prompt();
        terminal_writestring(command_buffer);
        line_move(end - command_index);
    }
}
