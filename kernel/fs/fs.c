/* The fs_* interface: chooses the root filesystem and forwards to the VFS. */
#include "fs_internal.h"

void fs_init(void) {
    klog_info("Initializing VFS and filesystem layer...");

    block_cache_init();
    vfs_init();
    fat_init();

    if (fat_available()) {
        fat_ops.name = fatfs_name();
        vfs_mount_root(&fat_ops);
        ramfs_init();
        vfs_mount("/dev", &dev_ops);
        vfs_mount("/proc", &proc_ops);
        klog_info("VFS mounted FAT root filesystem");
    } else {
        ramfs_init();
        vfs_mount_root(&ramfs_ops);
        vfs_mount("/dev", &dev_ops);
        vfs_mount("/proc", &proc_ops);
        klog_info("VFS mounted ramfs root filesystem");
    }
}

int fs_create(const char* name, const char* data, uint32_t size) {
    return vfs_create(name, data, size);
}

int fs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    return vfs_read(name, buffer, size, max_size);
}

int fs_delete(const char* name) {
    return vfs_delete(name);
}

int fs_list(fs_file_info_t** files, int* count) {
    return vfs_list(files, count);
}

const char* fs_get_type(void) {
    return vfs_get_root_type();
}

int fs_mkdir(const char* name) {
    return vfs_mkdir(name);
}

int fs_rmdir(const char* name) {
    return vfs_rmdir(name);
}

int fs_chdir(const char* name) {
    return vfs_chdir(name);
}

const char* fs_getcwd(void) {
    return vfs_getcwd();
}

void fs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    vfs_get_disk_info(total_kb, used_kb, free_kb);
}

int fs_mount(const char* type, const char* path) {
    if (!type || !path) return -1;
    if (strcmp(type, "proc") == 0 || strcmp(type, "procfs") == 0) return vfs_mount(path, &proc_ops);
    if (strcmp(type, "dev") == 0 || strcmp(type, "devfs") == 0) return vfs_mount(path, &dev_ops);
    if (strcmp(type, "ramfs") == 0) return vfs_mount(path, &ramfs_ops);
    if (strcmp(type, "root") == 0) return vfs_mount(path, fat_available() ? &fat_ops : &ramfs_ops);
    return -1;
}

int fs_umount(const char* path) {
    return vfs_umount(path);
}

int fs_mounts(char* buffer, uint32_t* size, uint32_t max_size) {
    return vfs_get_mounts(buffer, size, max_size);
}
