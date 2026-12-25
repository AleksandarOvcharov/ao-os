/* Creating, removing and entering directories. */
#include "fat_internal.h"

int fat_mkdir(const char* name) {
    fat_dir_entry_t e; if (!name || !*name || find_entry(current_cluster, name, 0, 0) == 0) return -1;
    uint32_t c = alloc_cluster(); if (!c) return -1;
    if (clear_cluster(c) != 0) { free_chain(c); return -1; }
    memset(&e, 0, sizeof(e)); e.attr = ATTR_DIRECTORY; set_entry_cluster(&e, c);
    fat_dir_entry_t dot; memset(&dot, 0, sizeof(dot)); memset(dot.name, ' ', 8); memset(dot.ext, ' ', 3); dot.name[0] = '.'; dot.attr = ATTR_DIRECTORY; set_entry_cluster(&dot, c); dir_write(c, 0, &dot);
    dot.name[1] = '.'; set_entry_cluster(&dot, current_cluster == root_cluster ? 0 : current_cluster); dir_write(c, 1, &dot);
    if (add_entry(current_cluster, name, &e) != 0) { free_chain(c); return -1; }
    return 0;
}

int fat_rmdir(const char* name) {
    fat_dir_entry_t e; int i; if (find_entry(current_cluster, name, &e, &i) || !(e.attr & ATTR_DIRECTORY)) return -1;
    if (e.name[0] == '.') return -1;   /* "." and ".." are not ours to remove */
    uint32_t c = entry_cluster(&e);
    for (int j = 2; j < MAX_DIR_ENTRIES; j++) { fat_dir_entry_t x; if (dir_read(c, j, &x) != 0 || x.name[0] == 0) break; if ((uint8_t)x.name[0] != 0xE5) return -1; }
    free_chain(c); return remove_entry(current_cluster, i);
}

/* Of a file or a folder, in the current one. The new name is written before the old one goes. */
int fat_rename(const char* from, const char* to) {
    fat_dir_entry_t e;
    int at, other;
    if (!fat_available() || !from || !*from || find_entry(current_cluster, from, &e, &at) != 0 || e.name[0] == '.') return -1;
    if (find_entry(current_cluster, to, 0, &other) == 0 && other != at) return -1;
    e.nt_reserved = 0;                          /* it may say that the old name is in small letters */
    if (add_entry(current_cluster, to, &e) != 0) return -1;
    return remove_entry(current_cluster, at);
}

int fat_chdir(const char* name) {
    if (!name || !*name || strcmp(name, "/") == 0) { current_cluster = root_cluster; cwd[0]='/'; cwd[1]=0; return 0; }
    if (strcmp(name, "..") == 0) {
        if (current_cluster == root_cluster) return 0;
        fat_dir_entry_t e; if (dir_read(current_cluster, 1, &e) != 0) return -1; uint32_t p = entry_cluster(&e); current_cluster = p ? p : root_cluster;
        int n = strlen(cwd); while (n > 1 && cwd[n-1] == '/') cwd[--n]=0; while (n > 1 && cwd[n-1] != '/') cwd[--n]=0; return 0;
    }
    fat_dir_entry_t e; if (find_entry(current_cluster, name, &e, 0) || !(e.attr & ATTR_DIRECTORY)) return -1;
    current_cluster = entry_cluster(&e); int n = strlen(cwd); if (n > 1 && cwd[n-1] != '/') cwd[n++]='/'; for (int i=0; name[i] && n<FS_MAX_FILENAME-1; i++) cwd[n++]=name[i]; cwd[n]=0; return 0;
}

const char* fat_getcwd(void) { return cwd; }
