/* The programs, files and folders that the menu's search finds */
#include "bar.h"
#include "found.h"
#include "string.h"
#include "utf8.h"

char programs[MAX_PROGRAMS][MAX_NAME + 1];
int program_count;
found_t files[MAX_FILES_FOUND];
int file_count;

int begins(const char* s, const char* part) {
    return !part[utf8_alike(s, part)];
}

int has(const char* s, const char* part) {
    while (*s && !begins(s, part)) s++;
    return *s || !*part;
}

/* Programs with an icon first: the others work in the terminal, and there may not be room for all. */
static int before(const char* a, const char* b) {
    char name[2][MAX_NAME + 1];
    strcpy(name[0], a);
    strcpy(name[1], b);
    for (int i = 0; i < 2; i++) name[i][strlen(name[i]) - 4] = '\0';
    int first = icon_known(name[0]);
    return first != icon_known(name[1]) ? first : strcmp(a, b) < 0;
}

/* 1 while a program works with the disk: reading would stop the desktop until it is done.
 * shortcut: one that begins right after this is waited for; a thread of its own for files when that is seen. */
static int disk_busy(void) { sys_state(1); return state.busy; }

/* Reads which programs /bin has now. One that is somewhere else is found by the search, like any file. The
 * desktop itself is none that one starts. */
void read_programs(void) {
    const entry_t* list;
    if (disk_busy()) return;                    /* those of the last time, then */
    program_count = 0;
    for (uint32_t from = 0, n; (n = (uint32_t)sys_folder("/bin", from, &list)) != 0; from += n)
        for (uint32_t i = 0; i < n && program_count < MAX_PROGRAMS; i++) {
            int len = (int)strlen(list[i].name), at = program_count;
            if (list[i].is_dir || len < 5 || len > MAX_NAME || !begins(list[i].name + len - 4, ".aob") || strcmp(list[i].name, "aode.aob") == 0) continue;
            for (; at > 0 && before(list[i].name, programs[at - 1]); at--) strcpy(programs[at], programs[at - 1]);
            strcpy(programs[at], list[i].name);
            program_count++;
        }
}

const char* last_name(const char* path) {
    const char* name = path;
    for (; *path; path++) if (*path == '/') name = path + 1;
    return name;
}

static void read_folder(const char* folder) {
    const entry_t* list;
    size_t len = strlen(folder);
    if (strcmp(folder, "/bin") == 0 || strcmp(folder, "/dev") == 0 || strcmp(folder, "/proc") == 0) return;
    for (uint32_t from = 0, n; file_count < MAX_FILES_FOUND && (n = (uint32_t)sys_folder(len ? folder : "/", from, &list)) != 0; from += n)
        for (uint32_t i = 0; i < n && file_count < MAX_FILES_FOUND; i++) {
            if (list[i].name[0] == '.' || len + strlen(list[i].name) + 2 > MAX_PATH) continue;
            strcpy(files[file_count].path, folder);
            strcat(files[file_count].path, "/");
            strcat(files[file_count].path, list[i].name);
            files[file_count++].folder = (int)list[i].is_dir;
        }
}

/* All files and folders; files[] is also the list of folders still to be looked into. */
int read_files(void) {
    if (disk_busy()) return 0;
    file_count = 0;
    read_folder("");
    for (int i = 0; i < file_count; i++) if (files[i].folder) read_folder(files[i].path);
    return 1;
}

void short_name(char out[MAX_NAME + 1], int program) {
    strcpy(out, programs[program]);
    out[strlen(out) - 4] = '\0';
}

static int ends(const char* path, const char* end) {
    size_t n = strlen(path), k = strlen(end);
    return n > k && begins(path + n - k, end);
}

const char* opener(int i) {
    const char* path = files[i].path;
    if (files[i].folder) return "files";
    return ends(path, ".aob") ? 0 : ends(path, ".bmp") ? "paint" : ends(path, ".csv") ? "sheet" : ends(path, ".wav") ? "play" : "notepad";
}
