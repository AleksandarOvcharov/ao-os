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
    process_t* p = process_get_current();
    uint32_t size = len, done = 0, want;
    char* piece = addr && user_out_ok(addr, len) ? user_piece(&size) : 0;
    if (!piece) return -1;
    handle_t h = handle_use(p, fd);
    int got, file = h.kind == HANDLE_FILE;      /* the others would wait for more than there is */
    if (file) fs_lock();                        /* what is read is in one piece, whoever shares the position */
    do {
        want = len - done < size ? len - done : size;
        got = handle_get(p, h, piece, want);
        if (got > 0 && copy_to_user(addr + done, piece, (uint32_t)got) != 0) got = -1;
        if (got > 0) done += (uint32_t)got;
    } while (file && got == (int)want && done < len);
    if (file) fs_unlock();
    handle_drop(h);
    return got < 0 && !done ? -1 : (int)done;
}

int sys_fwrite(int fd, uint64_t addr, uint32_t len) {
    uint32_t size = len, done = 0, want;
    char* piece = addr && user_buf_ok(addr, len) ? user_piece(&size) : 0;
    if (!piece) return -1;
    handle_t h = handle_use(process_get_current(), fd);
    int put, file = h.kind == HANDLE_FILE;
    if (file) fs_lock();
    do {
        want = len - done < size ? len - done : size;
        put = copy_from_user(piece, addr + done, want) == 0 ? handle_put(h, piece, want) : -1;
        if (put > 0) done += (uint32_t)put;
    } while (put == (int)want && done < len);
    if (file && put < 0 && done) {              /* a file takes all or says that it did not */
        file_seek(h.at, -(int64_t)done, 1);
        done = 0;
    }
    if (file) fs_unlock();
    handle_drop(h);
    return put < 0 && !done ? -1 : (int)done;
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
    int ends[2];
    ends[0] = handle_new(p, (handle_t){ HANDLE_PIPE_READ, (int16_t)at });
    ends[1] = handle_new(p, (handle_t){ HANDLE_PIPE_WRITE, (int16_t)at });
    if (ends[0] >= 0 && ends[1] >= 0 && copy_to_user(out_addr, ends, sizeof ends) == 0) return 0;
    handle_close(p, ends[0]);
    handle_close(p, ends[1]);
    return -1;
}
