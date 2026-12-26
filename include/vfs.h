#ifndef VFS_H
#define VFS_H

#include <stdint.h>
#include "fs.h"

#define VFS_MAX_MOUNTS 12

typedef struct {
    const char* name;
    int (*create)(const char* path, const char* data, uint32_t size);
    int (*read)(const char* path, char* buffer, uint32_t* size, uint32_t max_size);
    int (*delete)(const char* path);
    /* The list has room for VFS_MAX_MOUNTS more. */
    int (*list)(fs_file_info_t** files, int* count);
    int (*mkdir)(const char* path);
    int (*rmdir)(const char* path);
    int (*chdir)(const char* path);
    const char* (*getcwd)(void);
    void (*disk_info)(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);
    /* Optional: filesystems without them go through read()/create(), which caps files at FS_MAX_FILESIZE. */
    int (*read_at)(const char* path, uint32_t offset, char* buffer, uint32_t len);
    int (*write_at)(const char* path, uint32_t offset, const char* data, uint32_t len);
    int (*rename)(const char* path, const char* name);      /* 0: it cannot */
    /* For a driver with several volumes: called with the volume before any of the above. */
    void (*use)(int volume);
    int volume;
    int shown;                      /* the directory above lists the place where it is mounted */
    int (*get_access)(const char* path, fs_access_t* a);    /* 0: its files have no owners */
    int (*set_access)(const char* path, const fs_access_t* a);
} vfs_ops_t;

void vfs_init(void);
int vfs_full_path(char* out, int max, const char* path);     /* from the root, without "." and "..". 0 or -1 */
int vfs_path_in(const char* dir, char* out, int max, const char* path);      /* the same from this directory, without fs_lock() */
int vfs_may_keep(const char* path);     /* 1: what is read from this file stays the same until somebody writes; path is a full one */
int vfs_mount_root(const vfs_ops_t* ops);
int vfs_mount(const char* path, const vfs_ops_t* ops);
int vfs_umount(const char* path);
int vfs_get_mounts(char* buffer, uint32_t* size, uint32_t max_size);
const char* vfs_get_root_type(void);
int vfs_create(const char* path, const char* data, uint32_t size);
int vfs_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size);
int vfs_read_at(const char* path, uint32_t offset, char* buffer, uint32_t len);
int vfs_write_at(const char* path, uint32_t offset, const char* data, uint32_t len);
int vfs_delete(const char* path);
int vfs_rename(const char* path, const char* name);
int vfs_list(fs_file_info_t** files, int* count);
int vfs_mkdir(const char* path);
int vfs_rmdir(const char* path);
int vfs_get_access(const char* path, fs_access_t* a);
int vfs_set_access(const char* path, const fs_access_t* a);
int vfs_chdir(const char* path);
const char* vfs_getcwd(void);
int vfs_go(const char* dir);        /* to the directory with this absolute path; -1: stopped on the way */
void vfs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);

#endif
