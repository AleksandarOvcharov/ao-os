/* The fs_* interface: chooses the root filesystem and forwards to the VFS. */
#include "fs_internal.h"
#include "disk.h"
#include "partition.h"
#include "pmm.h"
#include "thread.h"

/* One caller in the filesystem at a time, except for what cache.c still knows: programs are preempted in the middle
 * of a call, and the drivers below keep global state (the current directory,
 * the cache, the shared listing). The same thread may take it again. Who takes
 * it finds the filesystem in its own current directory. */
static process_t* lock_owner;
static int lock_depth;
static uint32_t next_turn, turn;                   /* in the order they came: the first that looks would often be who had it last */
static const char seats[MAX_PROCESSES];            /* where each of those who wait sleeps */
static spinlock_t lock = SPINLOCK(LOCK_MUTEX);     /* for all of these */

static int take(int wait) {
    process_t* me = thread_current();
    uint64_t flags = spin_lock(&lock);
    int mine = lock_owner == me || turn == next_turn || wait;
    if (mine && lock_owner != me) {
        uint32_t my_turn = next_turn++;
        me->holds++;                               /* it is not ended while it has the lock, or waits for it */
        while (turn != my_turn) process_wait_on(&seats[my_turn % MAX_PROCESSES], &lock);
        lock_owner = me;
    }
    if (mine) lock_depth++;
    spin_unlock(&lock, flags);
    if (mine && lock_depth == 1) {
        removable_update();
        if (fs_go(me->program->cwd) != 0) vfs_go("/");      /* it is gone: fs_cwd_lost() */
    }
    return mine;
}

int fs_try_lock(void) { return take(0); }
void fs_lock(void) { take(1); }

void fs_unlock(void) {
    uint64_t flags = spin_lock(&lock);
    if (--lock_depth == 0) {
        lock_owner->holds--;
        lock_owner = 0;
        process_wake_all(&seats[++turn % MAX_PROCESSES]);
    }
    spin_unlock(&lock, flags);
}

/* For what changed something, perhaps also if it failed. */
static int changed(int r) {
    cache_forget();
    fs_unlock();
    return r;
}

static const vfs_ops_t* root = &ramfs_ops;

/* AO OS on ext4: the FAT volume it starts from is a small one, and the other begins right after it, in the same partition.
 * What is after the partition belongs to somebody else. */
static int mount_ext4_root(void) {
    uint32_t start, sectors, disk = fat_disk(), fat = fat_sectors();
    if (disk != disk_boot()) return -1;
    disk_boot_volume(&start, &sectors);
    if (fat >= sectors || ext4_mount(0, disk, start + fat, PARTITION_NONE) != 0) return -1;
    ext4_ops[0].name = ext4_name();
    root = &ext4_ops[0];
    vfs_mount_root(root);
    fat_ops[0].shown = 1;
    vfs_mount(FS_BOOT, &fat_ops[0]);
    return 0;
}

void fs_init(void) {
    klog_info("Initializing VFS and filesystem layer...");

    block_cache_init();
    cache_init();
    cache_forget();
    vfs_init();
    fat_init();

    if (fat_available()) {
        fat_ops[0].name = fatfs_name();
        if (mount_ext4_root() != 0) {
            fat_use(0);
            root = &fat_ops[0];
            fat_ops[0].shown = 0;
            vfs_mount_root(root);
        }
        ramfs_init();
        vfs_mount("/tmp", &ramfs_ops);
        klog_info(root == &fat_ops[0] ? "VFS mounted FAT root filesystem" : "VFS mounted ext4 root filesystem");
    } else {
        ramfs_init();
        root = &ramfs_ops;
        vfs_mount_root(root);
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

/* Another thread may be starting a program, which gets it too. */
static void set_cwd(const char* dir) {
    uint64_t flags = process_table_lock();
    strcpy(process_get_current()->cwd, dir);
    process_table_unlock(flags);
}

int fs_cwd_lost(void) {
    char* cwd = process_get_current()->cwd;
    fs_lock();
    int lost = strcmp(vfs_getcwd(), cwd) != 0;
    if (lost) set_cwd("/");
    fs_unlock();
    return lost;
}

uint32_t fs_user(void) { return process_get_current()->user; }

int fs_get_access(const char* name, fs_access_t* a) {
    fs_lock();
    int r = vfs_get_access(name, a);
    fs_unlock();
    return r;
}

int fs_set_access(const char* name, const fs_access_t* a) {
    fs_lock();
    int r = vfs_set_access(name, a);
    return changed(r);
}

const char* fs_getcwd(void) { return process_get_current()->cwd; }

int fs_create(const char* name, const char* data, uint32_t size) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_create(name, data, size);
    return changed(r);
}

int fs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    fs_lock();
    int r = vfs_read(name, buffer, size, max_size);
    fs_unlock();
    return r;
}

int fs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    static char around[2 * PAGE_SIZE];              /* a small piece brings in the pages it is in */
    int r = cache_read(name, offset, buffer, len);
    if (r >= 0) return r;
    fs_lock();
    uint32_t before = offset % PAGE_SIZE, all = (before + len + PAGE_SIZE - 1) / PAGE_SIZE * PAGE_SIZE;
    if (offset > 0x7FFFFFFF || len >= PAGE_SIZE || !vfs_may_keep(name)) {
        r = vfs_read_at(name, offset, buffer, len);
        uint32_t skip = (PAGE_SIZE - before) % PAGE_SIZE;
        if (r > (int)skip && vfs_may_keep(name)) cache_keep(name, offset + skip, buffer + skip, (uint32_t)r - skip, (uint32_t)r < len);
    } else {
        if (!all) all = PAGE_SIZE;
        r = vfs_read_at(name, offset - before, around, all);
        if (r >= 0) {
            cache_keep(name, offset - before, around, (uint32_t)r, (uint32_t)r < all);
            r = r > (int)before ? r - (int)before : 0;
            if (r > (int)len) r = (int)len;
            memcpy(buffer, around + before, (size_t)r);
        }
    }
    fs_unlock();
    return r;
}

int fs_write_at(const char* name, uint32_t offset, const char* data, uint32_t len) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_write_at(name, offset, data, len);
    return changed(r);
}

int fs_delete(const char* name) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_delete(name);
    return changed(r);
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
    int r = fs_is_system(name) ? -1 : vfs_mkdir(name);
    return changed(r);
}

int fs_rmdir(const char* name) {
    fs_lock();
    int r = fs_is_system(name) ? -1 : vfs_rmdir(name);
    return changed(r);
}

int fs_rename(const char* path, const char* name) {
    fs_lock();
    int r = fs_is_system(path) ? -1 : vfs_rename(path, name);
    return changed(r);
}

int fs_chdir(const char* name) {
    fs_lock();
    int r = vfs_chdir(name);
    if (r == 0) set_cwd(vfs_getcwd());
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
    if (strcmp(type, "root") == 0) return vfs_mount(path, root);
    return -1;
}

int fs_mount(const char* type, const char* path) {
    fs_lock();
    int r = mount_locked(type, path);
    return changed(r);
}

int fs_umount(const char* path) {
    fs_lock();
    int r = vfs_umount(path);
    return changed(r);
}

int fs_mounts(char* buffer, uint32_t* size, uint32_t max_size) {
    fs_lock();
    int r = vfs_get_mounts(buffer, size, max_size);
    fs_unlock();
    return r;
}
