/* The system calls for handles: files, pipes and the terminal (kernel/handle/). */
#include "syscall_internal.h"
#include "fs.h"
#include "pipe.h"

int sys_open(uint64_t name_addr, uint32_t flags) {
    process_t* p = process_get_current();
    char name[FS_MAX_FILENAME], dir[FS_MAX_FILENAME];
    if (flags > AO_O_APPEND || user_str_copy(name, name_addr, sizeof name) < 0) return -1;
    fs_lock();                      /* another thread may be changing the folder */
    strcpy(dir, p->cwd);
    fs_unlock();
    handle_t h = file_open(name, dir, flags);
    return h.kind == HANDLE_FREE ? -1 : handle_new(p, h);
}

int sys_read(int fd, uint64_t addr, uint32_t len) {
    if (!addr || !user_out_ok(addr, len)) return -1;
    return handle_read(process_get_current(), fd, (char*)(uintptr_t)addr, len);
}

int sys_fwrite(int fd, uint64_t addr, uint32_t len) {
    if (!addr || !user_buf_ok(addr, len)) return -1;
    return handle_write(process_get_current(), fd, (const char*)(uintptr_t)addr, len);
}

int sys_seek(int fd, int64_t offset, int whence) {
    handle_t h = handle_use(process_get_current(), fd);
    int pos = h.kind == HANDLE_FILE ? file_seek(h.at, offset, whence) : -1;
    handle_drop(h);
    return pos;
}

int sys_close(int fd) { return handle_close(process_get_current(), fd); }

/* out: two numbers, the end to read from and the end to write to. */
int sys_pipe(uint64_t out_addr) {
    process_t* p = process_get_current();
    if (!user_out_ok(out_addr, 2 * sizeof(int))) return -1;
    int at = pipe_create();
    if (at < 0) return -1;
    int from = handle_new(p, (handle_t){ HANDLE_PIPE_READ, (int16_t)at });
    int to = handle_new(p, (handle_t){ HANDLE_PIPE_WRITE, (int16_t)at });
    if (from < 0 || to < 0) {
        handle_close(p, from);
        handle_close(p, to);
        return -1;
    }
    ((int*)(uintptr_t)out_addr)[0] = from;
    ((int*)(uintptr_t)out_addr)[1] = to;
    return 0;
}
