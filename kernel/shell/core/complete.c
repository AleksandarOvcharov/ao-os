/* Tab: the rest of a command or a file name, or a list of what it can be. */
#include "shell_internal.h"
#include "fs.h"

typedef struct {
    const char* part;           /* what is typed of the name */
    size_t len;
    char rest[FS_MAX_FILENAME]; /* what all that fit have after it */
    int count, is_dir, show;    /* how many fit; the last one is a folder; 1: print them */
} match_t;

static int same(char a, char b) {
    if (a >= 'A' && a <= 'Z') a += 32;
    if (b >= 'A' && b <= 'Z') b += 32;
    return a == b;
}

static void try_name(match_t* m, const char* name, int is_dir) {
    size_t i = 0;
    while (i < m->len && name[i] && same(name[i], m->part[i])) i++;
    if (i < m->len) return;
    if (m->show) {
        terminal_writestring(name);
        terminal_writestring(is_dir ? "/  " : "  ");
        return;
    }
    name += i;
    if (m->count++ == 0) strncpy(m->rest, name, sizeof m->rest - 1);
    else {
        for (i = 0; m->rest[i] && same(m->rest[i], name[i]); i++) {}
        m->rest[i] = '\0';
    }
    m->is_dir = is_dir;
}

/* folder: "" is the current one. */
static void try_all(match_t* m, const char* folder, int commands) {
    char back[FS_MAX_FILENAME];
    fs_file_info_t* files;
    int n;
    for (int i = 0; commands && shell_builtin(i); i++) try_name(m, shell_builtin(i), 0);
    fs_lock();
    fs_cwd_into(back, sizeof back);
    if (!folder[0] || fs_chdir(folder) == 0) {
        if (fs_list(&files, &n) == 0)
            for (int i = 0; i < n; i++) {
                size_t len = strlen(files[i].name);
                if (!files[i].used || files[i].name[0] == '.') continue;
                if (commands && (files[i].is_directory || len < 5 || !same(files[i].name[len - 1], 'b') || files[i].name[len - 4] != '.')) continue;
                try_name(m, files[i].name, files[i].is_directory);
            }
        fs_chdir(back);
    }
    fs_unlock();
}

void shell_complete(void) {
    char folder[MAX_COMMAND_LENGTH];
    int word = command_index, name;
    command_buffer[command_index] = '\0';
    while (word > 0 && command_buffer[word - 1] != ' ' && command_buffer[word - 1] != '|') word--;
    for (name = command_index; name > word && command_buffer[name - 1] != '/'; name--) {}
    memcpy(folder, command_buffer + word, (size_t)(name - word));
    folder[name - word] = '\0';

    int first = word;                           /* a command, or what follows one? */
    while (first > 0 && command_buffer[first - 1] == ' ') first--;
    int commands = name == word && (first == 0 || command_buffer[first - 1] == '|');
    match_t m = { command_buffer + name, (size_t)(command_index - name), "", 0, 0, 0 };
    if (commands && !m.len) return;             /* everything fits */
    try_all(&m, folder, commands);
    if (!m.count) return;

    size_t more = strlen(m.rest);
    if (m.count == 1 && more < sizeof m.rest - 1) { m.rest[more++] = m.is_dir ? '/' : ' '; m.rest[more] = '\0'; }
    if (more) {
        for (size_t i = 0; m.rest[i] && command_index < MAX_COMMAND_LENGTH - 1; i++) {
            command_buffer[command_index++] = m.rest[i];
            terminal_putchar(m.rest[i]);
        }
        return;
    }
    terminal_putchar('\n');
    m.show = 1;
    try_all(&m, folder, commands);
    terminal_putchar('\n');
    shell_print_prompt();
    terminal_writestring(command_buffer);
}
