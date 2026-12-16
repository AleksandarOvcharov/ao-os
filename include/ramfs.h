#ifndef RAMFS_H
#define RAMFS_H

#include <stdint.h>
#include "fs.h"

#define MAX_FILES 32
#define MAX_FILENAME 32
#define MAX_FILESIZE FS_MAX_FILESIZE

/* RAMFS_ROOT as a parent index means "lives in /". */
#define RAMFS_ROOT (-1)

typedef struct {
    char name[MAX_FILENAME];   /* single path component, never contains '/' */
    char* data;                /* kmalloc()ed to the file's size; 0 if empty */
    uint32_t size;
    int parent;                /* index of parent directory, or RAMFS_ROOT */
    uint8_t used;
    uint8_t is_directory;
} ramfs_file_t;

/* Like the FAT backend, every name below is a single component resolved
 * against the current directory ("/" and ".." are accepted by chdir). */
void ramfs_init(void);
int ramfs_create(const char* name, const char* data, uint32_t size);
int ramfs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size);
int ramfs_delete(const char* name);
int ramfs_list(fs_file_info_t** files, int* count);
int ramfs_mkdir(const char* name);
int ramfs_rmdir(const char* name);
int ramfs_chdir(const char* name);
const char* ramfs_getcwd(void);

#endif
