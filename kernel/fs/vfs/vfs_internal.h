#ifndef VFS_INTERNAL_H
#define VFS_INTERNAL_H

#include "vfs.h"
#include "string.h"

/* mounts.c */
typedef struct {
    char path[32];
    const vfs_ops_t* ops;
} mount_t;

extern mount_t vfs_mounts[VFS_MAX_MOUNTS];
extern int vfs_mount_count;
extern int vfs_here;                /* the mount with the current directory */

int vfs_is_sep(char c);
const vfs_ops_t* vfs_ops_of(int i);
int vfs_mount_of(const char* path, const char** subpath);

/* path.c. Filesystems work in their current directory, one name at a time. For a path
 * with directories in it: go there, act on the last name, come back. */
typedef struct {
    const vfs_ops_t* ops;
    const char* name;               /* what to hand to ops */
    int moved;
    char back[FS_MAX_FILENAME];     /* the directory to return to */
} place_t;

int vfs_open_path(const char* path, place_t* p);
int vfs_close_path(place_t* p, int result);

#endif
