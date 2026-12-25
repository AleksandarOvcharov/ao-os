/* FAT, ext4 and ramfs as VFS filesystems. */
#include "../fs_internal.h"

static int fatfs_list(fs_file_info_t** files, int* count) {
    void* fat_entries;
    int fat_count;
    if (fat_list(&fat_entries, &fat_count) == 0) {
        *files = (fs_file_info_t*)fat_entries;
        *count = fat_count;
        return 0;
    }
    return -1;
}

const char* fatfs_name(void) {
    if (fat_get_type() == FAT_TYPE_16) return "FAT16";
    if (fat_get_type() == FAT_TYPE_32) return "FAT32";
    return "FAT12";
}

void ramfs_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    *total_kb = 0;
    *used_kb = 0;
    *free_kb = 0;
}

#define FAT_OPS(n) { "FAT", fat_create, fat_read, fat_delete, fatfs_list, \
    fat_mkdir, fat_rmdir, fat_chdir, fat_getcwd, fat_get_disk_info, fat_read_at, fat_write_at, fat_rename, fat_use, n, n > 0, 0, 0 }
vfs_ops_t fat_ops[FAT_VOLUMES] = { FAT_OPS(0), FAT_OPS(1), FAT_OPS(2), FAT_OPS(3) };

#define EXT4_OPS(n) { "ext4", ext4_create, ext4_read, ext4_delete, ext4_list, ext4_mkdir, ext4_rmdir, ext4_chdir, ext4_getcwd, ext4_get_disk_info, \
    ext4_read_at, ext4_write_at, ext4_rename, ext4_use, n, n > 0, ext4_get_access, ext4_set_access }
vfs_ops_t ext4_ops[EXT4_VOLUMES] = { EXT4_OPS(0), EXT4_OPS(1), EXT4_OPS(2), EXT4_OPS(3) };

const vfs_ops_t ramfs_ops = {
    "ramfs",
    ramfs_create, ramfs_read, ramfs_delete, ramfs_list,
    ramfs_mkdir, ramfs_rmdir, ramfs_chdir, ramfs_getcwd, ramfs_disk_info,
    ramfs_read_at, ramfs_write_at, ramfs_rename,
    0, 0, 1, 0, 0
};
