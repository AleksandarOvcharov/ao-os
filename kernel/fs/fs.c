/* The fs_* interface: chooses the root filesystem and forwards to the VFS. */
#include "fs_internal.h"
#include "entropy.h"
#include "thread.h"

/* One caller in the filesystem at a time: programs are preempted in the middle
 * of a call, and the drivers below keep global state (the current directory,
 * the cache, the shared listing). The same thread may take it again. Who takes
 * it finds the filesystem in its own current directory. */
static process_t* lock_owner;
static int lock_depth;

int fs_try_lock(void) {
    process_t* me = thread_current();
    uint64_t flags = arch_irq_save();
    int mine = lock_depth == 0 || lock_owner == me;
    if (mine) {
        lock_owner = me;
        if (lock_depth++ == 0) me->holds++;        /* it is not ended while it has the lock */
    }
    arch_irq_restore(flags);
    if (mine && lock_depth == 1) {
        removable_update();
        if (fs_go(me->program->cwd) != 0) vfs_go("/");      /* it is gone: fs_cwd_lost() */
    }
    return mine;
}

void fs_lock(void) {
    while (!fs_try_lock()) {
        uint64_t flags = arch_irq_save();
        if (lock_depth) process_wait_on(&lock_depth);
        arch_irq_restore(flags);
    }
}

void fs_unlock(void) {
    uint64_t flags = arch_irq_save();
    if (--lock_depth == 0) {
        lock_owner->holds--;
        process_wake_all(&lock_depth);
    }
    arch_irq_restore(flags);
}

void fs_init(void) {
    klog_info("Initializing VFS and filesystem layer...");

    block_cache_init();
    vfs_init();
    fat_init();

    if (fat_available()) {
        fat_ops[0].name = fatfs_name();
        vfs_mount_root(&fat_ops[0]);
        ramfs_init();
        vfs_mount("/tmp", &ramfs_ops);
        klog_info("VFS mounted FAT root filesystem");
    } else {
        ramfs_init();
        vfs_mount_root(&ramfs_ops);
        klog_info("VFS mounted ramfs root filesystem");
    }
    vfs_mount("/dev", &dev_ops);
    vfs_mount("/proc", &proc_ops);
    system_files_init();
    removable_init();
}

int fs_go(const char* dir) {
    return strcmp(vfs_getcwd(), dir) == 0 ? 0 : vfs_go(dir);
}

int fs_cwd_lost(void) {
    char* cwd = process_get_current()->cwd;
    fs_lock();
    int lost = strcmp(vfs_getcwd(), cwd) != 0;
    if (lost) strcpy(cwd, "/");
    fs_unlock();
    return lost;
}

const char* fs_getcwd(void) { return process_get_current()->cwd; }

int fs_create(const char* name, const char* data, uint32_t size) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_create(name, data, size);
    fs_unlock();
    return r;
}

int fs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    fs_lock();
    int r = vfs_read(name, buffer, size, max_size);
    fs_unlock();
    return r;
}

int fs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    fs_lock();
    int r = vfs_read_at(name, offset, buffer, len);
    fs_unlock();
    return r;
}

int fs_write_at(const char* name, uint32_t offset, const char* data, uint32_t len) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_write_at(name, offset, data, len);
    fs_unlock();
    return r;
}

int fs_delete(const char* name) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_delete(name);
    fs_unlock();
    return r;
}

int fs_list(fs_file_info_t** files, int* count) {
    fs_lock();
    int r = vfs_list(files, count);
    fs_unlock();
    return r;
}

const char* fs_get_type(void) {
    fs_lock();
    const char* r = vfs_get_root_type();
    fs_unlock();
    return r;
}

int fs_mkdir(const char* name) {
    fs_lock();
    int r = vfs_mkdir(name);
    fs_unlock();
    return r;
}

int fs_rmdir(const char* name) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_rmdir(name);
    fs_unlock();
    return r;
}

int fs_rename(const char* path, const char* name) {
    fs_lock();
    int r = fs_is_system(path) ? -1 : vfs_rename(path, name);
    fs_unlock();
    return r;
}

int fs_chdir(const char* name) {
    fs_lock();
    int r = vfs_chdir(name);
    if (r == 0) strcpy(process_get_current()->cwd, vfs_getcwd());
    fs_unlock();
    return r;
}

void fs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    fs_lock();
    vfs_get_disk_info(total_kb, used_kb, free_kb);
    fs_unlock();
}

static int mount_locked(const char* type, const char* path) {
    if (!type || !path) return -1;
    if (strcmp(type, "proc") == 0 || strcmp(type, "procfs") == 0) return vfs_mount(path, &proc_ops);
    if (strcmp(type, "dev") == 0 || strcmp(type, "devfs") == 0) return vfs_mount(path, &dev_ops);
    if (strcmp(type, "ramfs") == 0) return vfs_mount(path, &ramfs_ops);
    if (strcmp(type, "root") == 0) {
        fat_use(0);
        return vfs_mount(path, fat_available() ? &fat_ops[0] : &ramfs_ops);
    }
    return -1;
}

int fs_mount(const char* type, const char* path) {
    fs_lock();
    int r = mount_locked(type, path);
    fs_unlock();
    return r;
}

int fs_umount(const char* path) {
    fs_lock();
    int r = vfs_umount(path);
    fs_unlock();
    return r;
}

int fs_mounts(char* buffer, uint32_t* size, uint32_t max_size) {
    fs_lock();
    int r = vfs_get_mounts(buffer, size, max_size);
    fs_unlock();
    return r;
}
