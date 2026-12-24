/* The program's heap and mappings. */
#include "syscall_internal.h"
#include "fs.h"
#include "shared.h"
#include "string.h"
#include "vfs.h"

/* Moves the end of the heap by delta bytes and returns where it was, or -1. */
int64_t sys_sbrk(int64_t delta) {
    process_t* p = process_get_current();
    kmutex_lock(&p->memory);
    int64_t was = (int64_t)process_heap_move(p, delta);
    kmutex_unlock(&p->memory);
    return was;
}

/* size bytes of new memory, zeros or (name_addr not 0) what is in the file. Its address, or -1. */
int64_t sys_mmap(uint64_t name_addr, uint64_t size) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME], file[FS_MAX_FILENAME] = "";
    if (name_addr) {
        if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
        fs_lock();
        int ok = fs_go(p->cwd) == 0 && vfs_full_path(file, sizeof file, name) == 0 &&
                 fs_read_at(file, 0, 0, 0) == 0;
        fs_unlock();
        if (!ok) return -1;
    }
    kmutex_lock(&p->memory);
    int64_t at = (int64_t)process_map(p, size, file, 0);
    kmutex_unlock(&p->memory);
    return at;
}

/* size bytes that every program sees which gives the same name. Their address, or -1. */
int64_t sys_shared(uint64_t name_addr, uint64_t size) {
    process_t* p = process_get_current();
    char name[32];
    if (user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    int n = shared_open(name, size);
    if (n < 0) return -1;
    kmutex_lock(&p->memory);
    int64_t at = (int64_t)process_map(p, size, "", n + 1);
    kmutex_unlock(&p->memory);
    if (at == -1) shared_drop(n);
    return at;
}

int sys_munmap(uint64_t addr) {
    process_t* p = process_get_current();
    kmutex_lock(&p->memory);
    int r = process_unmap(p, addr);
    kmutex_unlock(&p->memory);
    return r;
}
