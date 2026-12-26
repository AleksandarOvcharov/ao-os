/* The programs, files and folders that the menu's search finds */
#include "bar.h"
#include "found.h"
#include "fs.h"
#include "string.h"

char programs[MAX_PROGRAMS][MAX_NAME + 1];
int program_count;
found_t files[MAX_FILES_FOUND];
int file_count;

int begins(const char* s, const char* part) {
    while (*part && (*s | 32) == (*part | 32)) { s++; part++; }
    return !*part;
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

/* Reads which programs /bin has now. One that is somewhere else is found by the search, like any file. */
void read_programs(void) {
    fs_file_info_t* files;
    int n;
    if (!fs_try_lock()) return;                 /* the disk is busy: those of the last time, then */
    if (fs_go("/bin") == 0 && fs_list(&files, &n) == 0) {
        program_count = 0;
        for (int i = 0; i < n && program_count < MAX_PROGRAMS; i++) {
            int len = (int)strlen(files[i].name), at = program_count;
            if (files[i].is_directory || len < 5 || len > MAX_NAME || !begins(files[i].name + len - 4, ".aob")) continue;
            for (; at > 0 && before(files[i].name, programs[at - 1]); at--) strcpy(programs[at], programs[at - 1]);
            strcpy(programs[at], files[i].name);
            program_count++;
        }
    }
    fs_unlock();
}

const char* last_name(const char* path) {
    const char* name = path;
    for (; *path; path++) if (*path == '/') name = path + 1;
    return name;
}

static void read_folder(const char* folder) {
    fs_file_info_t* list;
    int n;
    size_t len = strlen(folder);
    if (strcmp(folder, "/bin") == 0 || strcmp(folder, "/dev") == 0 || strcmp(folder, "/proc") == 0) return;
    if (fs_go(len ? folder : "/") != 0 || fs_list(&list, &n) != 0) return;
    for (int i = 0; i < n && file_count < MAX_FILES_FOUND; i++) {
        size_t own = strlen(list[i].name);
        if (!list[i].used && !list[i].is_directory) continue;
        if (list[i].name[0] == '.' || len + own + 2 > MAX_PATH) continue;
        strcpy(files[file_count].path, folder);
        strcat(files[file_count].path, "/");
        strcat(files[file_count].path, list[i].name);
        files[file_count++].folder = list[i].is_directory;
    }
}

/* All files and folders; files[] is also the list of folders still to be looked into. */
int read_files(void) {
    if (!fs_try_lock()) return 0;
    file_count = 0;
    read_folder("");
    for (int i = 0; i < file_count; i++) if (files[i].folder) read_folder(files[i].path);
    fs_unlock();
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
