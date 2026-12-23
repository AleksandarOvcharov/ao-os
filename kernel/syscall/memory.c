/* The program's heap and mappings. */
#include "syscall_internal.h"
#include "fs.h"
#include "string.h"
#include "vfs.h"

/* Moves the end of the heap by delta bytes and returns where it was, or -1. */
int64_t sys_sbrk(int64_t delta) {
    process_t* p = process_get_current();
    return p->is_user ? (int64_t)process_heap_move(p, delta) : -1;
}

/* size bytes of new memory, zeros or (name_addr not 0) what is in the file. Its address, or -1. */
int64_t sys_mmap(uint64_t name_addr, uint64_t size) {
    process_t* p = process_get_current();
    char file[FS_MAX_FILENAME] = "";
    if (!p->is_user) return -1;
    if (name_addr) {
        if (user_str_len(name_addr) < 0) return -1;
        fs_lock();
        int ok = fs_go(p->cwd) == 0 && vfs_full_path(file, sizeof file, (const char*)(uintptr_t)name_addr) == 0 &&
                 fs_read_at(file, 0, 0, 0) == 0;
        fs_unlock();
        if (!ok) return -1;
    }
    return (int64_t)process_map(p, size, file);
}

int sys_munmap(uint64_t addr) {
    process_t* p = process_get_current();
    return p->is_user ? process_unmap(p, addr) : -1;
}
