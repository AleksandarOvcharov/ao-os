/* /dev: null and zero. */
#include "../fs_internal.h"

static fs_file_info_t dev_entries[2];

static int dev_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    if (!path) return -1;
    if (strcmp(path, "null") == 0) { *size = 0; return 0; }
    if (strcmp(path, "zero") == 0) {
        if (max_size < 512) { *size = 512; return -1; }
        memset(buffer, 0, 512);
        *size = 512;
        return 0;
    }
    return -1;
}

static int dev_list(fs_file_info_t** files, int* count) {
    memset(dev_entries, 0, sizeof(dev_entries));
    strcpy(dev_entries[0].name, "null"); dev_entries[0].used = 1;
    strcpy(dev_entries[1].name, "zero"); dev_entries[1].used = 1;
    *files = dev_entries;
    *count = 2;
    return 0;
}

static const char* dev_cwd(void) { return "/dev"; }

const vfs_ops_t dev_ops = {
    "devfs",
    readonly_fail, dev_read, path_fail, dev_list,
    path_fail, path_fail, chdir_fail, dev_cwd, ramfs_disk_info,
    0, 0, 0, 0, 0
};
