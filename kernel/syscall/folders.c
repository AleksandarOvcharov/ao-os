/* The system calls for folders and whole files, in the program's current directory. */
#include "syscall_internal.h"
#include "fs.h"

/* Takes the filesystem and goes to dir. On -1 nothing is held and no call was made. */
static int enter(const char* dir) {
    fs_lock();
    if (fs_go(dir) != 0) {
        fs_unlock();
        return -1;
    }
    return 0;
}

/* A whole file at once. The filesystem frees the old contents only when the new ones are in place. */
int sys_write_file(uint64_t name_addr, uint64_t addr, uint32_t len) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME];
    if (user_str_copy(name, name_addr, sizeof name) < 0 || !user_buf_ok(addr, len)) return -1;
    if (enter(p->cwd) != 0) return -1;
    char* data = user_whole(addr, len);         /* inside the lock: it is not ended before it gave this back */
    int r = data ? fs_create(name, data, len) : -1;
    if (data) user_whole_free(data, len);
    fs_unlock();
    return r == 0 ? 0 : -1;
}

/* Entries index, index+1, ... of the process's current directory, up to count
 * (0 means 1) at once: how many were filled in, 0 past the end. */
int sys_readdir(uint32_t index, uint64_t out_addr, uint32_t count) {
    process_t* p = process_get_current();
    if (count == 0) count = 1;
    if (count > 64) count = 64;
    if (!p || !user_out_ok(out_addr, count * sizeof(ao_dirent_t))) return -1;
    fs_file_info_t* list; int total;
    if (enter(p->cwd) != 0) return -1;          /* the listing is one shared buffer */
    int r = -1;
    if (fs_list(&list, &total) == 0) {
        r = 0;
        for (; r < (int)count && index + (uint32_t)r < (uint32_t)total; r++) {
            fs_file_info_t* e = &list[index + (uint32_t)r];
            ao_dirent_t out = { .size = e->size, .is_dir = e->is_directory };
            strncpy(out.name, e->name, sizeof out.name - 1);
            if (copy_to_user(out_addr + (uint32_t)r * sizeof out, &out, sizeof out) != 0) { r = -1; break; }
        }
    }
    fs_unlock();
    return r;
}

int sys_mkdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME];
    if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_mkdir(name);
    fs_unlock();
    return r;
}

int sys_unlink(uint64_t name_addr) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME];
    if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_delete(name);
    fs_unlock();
    return r;
}

int sys_rename(uint64_t path_addr, uint64_t name_addr) {
    process_t* p = process_get_current();
    char path[FS_MAX_FILENAME], name[FS_MAX_FILENAME];
    if (user_str_copy(path, path_addr, sizeof path) < 0 || user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_rename(path, name);
    fs_unlock();
    return r;
}

/* Of the disk that the program's current directory is on. */
int sys_disk(uint64_t total_addr, uint64_t free_addr) {
    uint32_t total, used, spare;
    if (!user_out_ok(total_addr, sizeof total) || !user_out_ok(free_addr, sizeof spare)) return -1;
    if (enter(process_get_current()->cwd) != 0) return -1;
    fs_get_disk_info(&total, &used, &spare);
    fs_unlock();
    return copy_to_user(total_addr, &total, sizeof total) != 0 || copy_to_user(free_addr, &spare, sizeof spare) != 0 ? -1 : 0;
}

int sys_rmdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME];
    if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_rmdir(name);
    fs_unlock();
    return r;
}

/* "" is the user's own folder. */
int sys_chdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME];
    if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_chdir(*name ? name : p->home);
    fs_unlock();
    return r;
}

int sys_getcwd(uint64_t addr, uint32_t len) {
    process_t* p = process_get_current();
    char cwd[FS_MAX_FILENAME];
    fs_lock();
    strcpy(cwd, p->cwd);
    fs_unlock();
    uint32_t n = (uint32_t)strlen(cwd);
    if (n + 1 > len || copy_to_user(addr, cwd, n + 1) != 0) return -1;
    return (int)n;
}
