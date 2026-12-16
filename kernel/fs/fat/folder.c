/* Creating, removing and entering directories. */
#include "fat_internal.h"

int fat_mkdir(const char* name) {
    fat_dir_entry_t e; if (!name || !*name || find_entry(current_cluster, name, 0, 0) == 0) return -1;
    int index = free_entry_index(current_cluster); uint32_t c = alloc_cluster(); if (index < 0 || !c) return -1;
    memset(&e, 0, sizeof(e)); char sfn[11]; make_sfn(name, sfn); memcpy(e.name, sfn, 8); memcpy(e.ext, sfn + 8, 3); e.attr = ATTR_DIRECTORY; set_entry_cluster(&e, c);
    fat_dir_entry_t dot; memset(&dot, 0, sizeof(dot)); memset(dot.name, ' ', 8); memset(dot.ext, ' ', 3); dot.name[0] = '.'; dot.attr = ATTR_DIRECTORY; set_entry_cluster(&dot, c); dir_write(c, 0, &dot);
    dot.name[1] = '.'; set_entry_cluster(&dot, current_cluster == root_cluster ? 0 : current_cluster); dir_write(c, 1, &dot);
    return dir_write(current_cluster, index, &e);
}

int fat_rmdir(const char* name) {
    fat_dir_entry_t e; int i; if (find_entry(current_cluster, name, &e, &i) || !(e.attr & ATTR_DIRECTORY)) return -1;
    uint32_t c = entry_cluster(&e);
    for (int j = 2; j < MAX_DIR_ENTRIES; j++) { fat_dir_entry_t x; if (dir_read(c, j, &x) != 0 || x.name[0] == 0) break; if ((uint8_t)x.name[0] != 0xE5) return -1; }
    free_chain(c); e.name[0] = (char)0xE5; return dir_write(current_cluster, i, &e);
}

int fat_chdir(const char* name) {
    if (!name || !*name || strcmp(name, "/") == 0) { current_cluster = type == FAT_TYPE_32 ? root_cluster : 0; cwd[0]='/'; cwd[1]=0; return 0; }
    if (strcmp(name, "..") == 0) {
        if ((type != FAT_TYPE_32 && current_cluster == 0) || (type == FAT_TYPE_32 && current_cluster == root_cluster)) return 0;
        fat_dir_entry_t e; if (dir_read(current_cluster, 1, &e) != 0) return -1; uint32_t p = entry_cluster(&e); current_cluster = p ? p : (type == FAT_TYPE_32 ? root_cluster : 0);
        int n = strlen(cwd); while (n > 1 && cwd[n-1] == '/') cwd[--n]=0; while (n > 1 && cwd[n-1] != '/') cwd[--n]=0; return 0;
    }
    fat_dir_entry_t e; if (find_entry(current_cluster, name, &e, 0) || !(e.attr & ATTR_DIRECTORY)) return -1;
    current_cluster = entry_cluster(&e); int n = strlen(cwd); if (n > 1 && cwd[n-1] != '/') cwd[n++]='/'; for (int i=0; name[i] && n<FS_MAX_FILENAME-1; i++) cwd[n++]=name[i]; cwd[n]=0; return 0;
}

const char* fat_getcwd(void) { return cwd; }
