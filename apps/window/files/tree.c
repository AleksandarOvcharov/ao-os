/* Copying and deleting, also whole folders */
#include "files.h"

int is_folder(const char* path) {
    int yes = ao_chdir(path) == 0;
    if (yes) ao_chdir(cwd);
    return yes;
}

int is_there(const char* path) {
    int fd = ao_open(path);
    if (fd >= 0) ao_close(fd);
    return fd >= 0 || is_folder(path);
}

/* 0, or -1 and no copy. */
int copy_file(const char* from, const char* to) {
    static char part[65536];
    int in = ao_open(from), n = -1;
    if (in < 0) return -1;
    int out = ao_write_file(to, "", 0) == 0 ? ao_open_mode(to, AO_O_APPEND) : -1;
    if (out >= 0) {
        while ((n = ao_read(in, part, sizeof part)) > 0) if (ao_fwrite(out, part, (uint32_t)n) != n) { n = -1; break; }
        ao_close(out);
        if (n < 0) ao_unlink(to);
    }
    ao_close(in);
    return n;
}

/* folder/name into out[256]. 0: too long. */
int join(char* out, const char* folder, const char* name) {
    size_t n = ao_strlen(folder);
    if (n + ao_strlen(name) + 2 > 256) return 0;
    ao_strcpy(out, folder);
    if (n && out[n - 1] != '/') out[n++] = '/';
    ao_strcpy(out + n, name);
    return 1;
}

/* What is number i in this folder; 0: there is no more. */
static int entry(const char* folder, uint32_t i, ao_dirent_t* d) { return ao_chdir(folder) == 0 && ao_readdir_n(i, d, 1) == 1; }

static int is_dots(const char* name) { return name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])); }

/* Both are whole paths. They leave the current folder anywhere: the caller goes back. 0, or -1 at the first problem. */
int copy_tree(const char* from, const char* to, int depth) {
    ao_dirent_t d;
    char a[256], b[256];
    if (depth > 16 || ao_mkdir(to) != 0) return -1;
    for (uint32_t i = 0; entry(from, i, &d); i++) {
        if (is_dots(d.name)) continue;
        if (!join(a, from, d.name) || !join(b, to, d.name)) return -1;
        if ((d.is_dir ? copy_tree(a, b, depth + 1) : copy_file(a, b)) != 0) return -1;
    }
    return 0;
}

int delete_tree(const char* path, int depth) {
    ao_dirent_t d;
    char a[256];
    if (depth > 16) return -1;
    for (uint32_t i = 0; entry(path, i, &d); ) {
        if (is_dots(d.name)) { i++; continue; }
        if (!join(a, path, d.name) || (d.is_dir ? delete_tree(a, depth + 1) : ao_unlink(a)) != 0) return -1;
    }
    ao_chdir("/");
    return ao_rmdir(path);
}
