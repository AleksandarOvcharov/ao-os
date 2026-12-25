#ifndef FS_INTERNAL_H
#define FS_INTERNAL_H

/* Private to kernel/fs/. */

#include "fs.h"
#include "ramfs.h"
#include "fat.h"
#include "ext4.h"
#include "vfs.h"
#include "block_cache.h"
#include "klog.h"
#include "process.h"
#include "string.h"
#include "net.h"

const char* fatfs_name(void);
void ramfs_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb);
extern vfs_ops_t fat_ops[FAT_VOLUMES];
extern const vfs_ops_t ext4_ops[EXT4_VOLUMES];
void removable_init(void);
void removable_update(void);          /* inside fs_lock(): mounts the disks that came, unmounts those that left */
extern const vfs_ops_t ramfs_ops;
int readonly_fail(const char* path, const char* data, uint32_t size);
int path_fail(const char* path);
int chdir_flat(const char* path);
void system_files_init(void);
extern const vfs_ops_t proc_ops;
extern const vfs_ops_t dev_ops;

#endif
