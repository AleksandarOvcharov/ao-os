/* Open files: a path and a position. Reads go straight to the filesystem, so
 * a file may be any size. */
#include "handle.h"
#include "fs.h"
#include "kmutex.h"
#include "string.h"
#include "syscall.h"
#include "vfs.h"

#define FILES 256               /* of all programs */

static struct {
    int users;
    uint32_t pos, flags;
    kmutex_t held;
    char name[2 * FS_MAX_FILENAME];         /* from the root */
} files[FILES];

void file_share(int at) { __sync_fetch_and_add(&files[at].users, 1); }
void file_drop(int at) { __sync_fetch_and_sub(&files[at].users, 1); }

void file_hold(int at) { kmutex_lock(&files[at].held); }
void file_release(int at) { kmutex_unlock(&files[at].held); }

/* -1 if there is none: fs_read() reports the size of a file that does not fit in a zero-byte buffer. */
static long file_size(int at) {
    uint32_t size = 0xFFFFFFFF;
    int r = fs_read(files[at].name, 0, &size, 0);
    return r == 0 || size != 0xFFFFFFFF ? (long)size : -1;
}

handle_t file_open(const char* name, const char* dir, uint32_t flags) {
    handle_t none = { HANDLE_FREE, 0 };
    int at = 0;
    while (at < FILES && (files[at].users || !__sync_bool_compare_and_swap(&files[at].users, 0, 1))) at++;
    if (at == FILES) return none;
    files[at].pos = 0;
    files[at].flags = flags;
    char* path = files[at].name;
    int ok = vfs_path_in(dir, path, sizeof files[at].name, name) == 0;
    if (ok && flags == AO_O_WRITE) ok = fs_create(path, "", 0) == 0;
    else if (ok) ok = fs_read_at(path, 0, 0, 0) == 0 || (flags == AO_O_APPEND && fs_create(path, "", 0) == 0);
    if (ok) return (handle_t){ HANDLE_FILE, (int16_t)at };
    file_drop(at);
    return none;
}

int file_read(int at, char* data, uint32_t len) {
    if (files[at].flags != AO_O_READ) return -1;
    int n = fs_read_at(files[at].name, files[at].pos, data, len);
    if (n > 0) files[at].pos += (uint32_t)n;
    return n;
}

int file_write(int at, const char* data, uint32_t len) {
    if (files[at].flags == AO_O_READ) return -1;
    fs_lock();
    long pos = files[at].flags == AO_O_APPEND ? file_size(at) : (long)files[at].pos;    /* an append finds the end, undisturbed */
    int ok = pos >= 0 && len <= 0x7FFFFFFF - (uint32_t)pos && fs_write_at(files[at].name, (uint32_t)pos, data, len) == 0;
    if (ok) files[at].pos = (uint32_t)pos + len;
    fs_unlock();
    return ok ? (int)len : -1;
}

/* whence 0: from the start, 1: from the current place, 2: from the end. */
int file_seek(int at, int64_t offset, int whence) {
    if (whence < 0 || whence > 2) return -1;
    int64_t base = whence == 0 ? 0 : whence == 1 ? (int64_t)files[at].pos : file_size(at), pos = -1;
    if (base >= 0 && offset >= -0x7FFFFFFF && offset <= 0x7FFFFFFF) pos = base + offset;
    if (pos > 0x7FFFFFFF) pos = -1;
    if (pos >= 0) files[at].pos = (uint32_t)pos;
    return pos < 0 ? -1 : (int)pos;
}
