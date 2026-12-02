#include "ramfs.h"
#include "string.h"
#include "klog.h"

/* In-memory fallback filesystem, used when no FAT volume is found.
 * Entries form a tree through parent indices, so directories behave like
 * the FAT backend: names are single components relative to the cwd. */

static ramfs_file_t files[MAX_FILES];
static int cwd_index = RAMFS_ROOT;
static char cwd_path[FS_MAX_FILENAME] = "/";

/* Listing handed out by ramfs_list(); rebuilt on every call. */
static fs_file_info_t list_buf[MAX_FILES];

static int valid_name(const char* name) {
    if (!name || !*name) return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    if (strlen(name) >= MAX_FILENAME) return 0;
    for (const char* p = name; *p; p++) if (*p == '/') return 0;
    return 1;
}

/* Index of `name` inside the current directory, or -1. */
static int find(const char* name) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (files[i].used && files[i].parent == cwd_index && strcmp(files[i].name, name) == 0)
            return i;
    }
    return -1;
}

static int alloc_entry(const char* name, int is_dir) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (!files[i].used) {
            memset(&files[i], 0, sizeof(files[i]));
            files[i].used = 1;
            files[i].is_directory = (uint8_t)is_dir;
            files[i].parent = cwd_index;
            strncpy(files[i].name, name, MAX_FILENAME - 1);
            return i;
        }
    }
    return -1;
}

void ramfs_init(void) {
    klog_info("Initializing RAM filesystem...");
    memset(files, 0, sizeof(files));
    cwd_index = RAMFS_ROOT;
    strcpy(cwd_path, "/");
    klog_info("RAM filesystem initialized");
}

int ramfs_create(const char* name, const char* data, uint32_t size) {
    if (size > MAX_FILESIZE || !valid_name(name)) return -1;

    int i = find(name);
    if (i >= 0 && files[i].is_directory) return -1;
    if (i < 0 && (i = alloc_entry(name, 0)) < 0) return -1;

    memset(files[i].data, 0, MAX_FILESIZE);
    if (size) memcpy(files[i].data, data, size);
    files[i].size = size;
    return 0;
}

int ramfs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    int i = find(name);
    if (i < 0 || files[i].is_directory) return -1;
    if (files[i].size > max_size) { *size = files[i].size; return -1; }
    memcpy(buffer, files[i].data, files[i].size);
    *size = files[i].size;
    return 0;
}

int ramfs_delete(const char* name) {
    int i = find(name);
    if (i < 0 || files[i].is_directory) return -1;
    memset(&files[i], 0, sizeof(files[i]));
    return 0;
}

int ramfs_list(fs_file_info_t** out, int* count) {
    int n = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!files[i].used || files[i].parent != cwd_index) continue;
        memset(&list_buf[n], 0, sizeof(list_buf[n]));
        strncpy(list_buf[n].name, files[i].name, FS_MAX_FILENAME - 1);
        list_buf[n].size = files[i].size;
        list_buf[n].used = 1;
        list_buf[n].is_directory = files[i].is_directory;
        n++;
    }
    *out = list_buf;
    *count = n;
    return 0;
}

int ramfs_mkdir(const char* name) {
    if (!valid_name(name) || find(name) >= 0) return -1;
    return alloc_entry(name, 1) >= 0 ? 0 : -1;
}

int ramfs_rmdir(const char* name) {
    int i = find(name);
    if (i < 0 || !files[i].is_directory) return -1;
    for (int j = 0; j < MAX_FILES; j++)
        if (files[j].used && files[j].parent == i) return -1;  /* not empty */
    memset(&files[i], 0, sizeof(files[i]));
    return 0;
}

int ramfs_chdir(const char* name) {
    if (!name || !*name || strcmp(name, "/") == 0) {
        cwd_index = RAMFS_ROOT;
        strcpy(cwd_path, "/");
        return 0;
    }
    if (strcmp(name, ".") == 0) return 0;
    if (strcmp(name, "..") == 0) {
        if (cwd_index == RAMFS_ROOT) return 0;
        cwd_index = files[cwd_index].parent;
        int n = (int)strlen(cwd_path);
        while (n > 1 && cwd_path[n - 1] != '/') cwd_path[--n] = '\0';
        if (n > 1) cwd_path[--n] = '\0';   /* drop the trailing '/' */
        return 0;
    }

    int i = find(name);
    if (i < 0 || !files[i].is_directory) return -1;
    int n = (int)strlen(cwd_path);
    if (n + 1 + (int)strlen(name) >= FS_MAX_FILENAME) return -1;
    cwd_index = i;
    if (n > 1) cwd_path[n++] = '/';
    strcpy(cwd_path + n, name);
    return 0;
}

const char* ramfs_getcwd(void) {
    return cwd_path;
}
