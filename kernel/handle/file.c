/* Open files: a name, the directory it was opened in and a position. Reads go straight to the filesystem, so
 * a file may be any size. */
#include "handle.h"
#include "entropy.h"
#include "fs.h"
#include "string.h"
#include "syscall.h"

#define FILES 64                /* of all programs */

static struct {
    int users;
    uint32_t pos, flags;
    char name[FS_MAX_FILENAME], dir[FS_MAX_FILENAME];
} files[FILES];

void file_share(int at) {
    uint64_t irq = arch_irq_save();
    files[at].users++;
    arch_irq_restore(irq);
}

void file_drop(int at) {
    uint64_t irq = arch_irq_save();
    files[at].users--;
    arch_irq_restore(irq);
}

/* Takes the filesystem and goes to dir. On -1 nothing is held. */
static int enter(const char* dir) {
    fs_lock();
    if (fs_go(dir) == 0) return 0;
    fs_unlock();
    return -1;
}

/* Inside enter(). -1 if there is none: fs_read() reports the size of a file that does not fit in a zero-byte buffer. */
static long file_size(int at) {
    uint32_t size = 0xFFFFFFFF;
    int r = fs_read(files[at].name, 0, &size, 0);
    return r == 0 || size != 0xFFFFFFFF ? (long)size : -1;
}

handle_t file_open(const char* name, const char* dir, uint32_t flags) {
    handle_t none = { HANDLE_FREE, 0 };
    int at = 0;
    uint64_t irq = arch_irq_save();
    while (at < FILES && files[at].users) at++;
    if (at < FILES) files[at].users = 1;
    arch_irq_restore(irq);
    if (at == FILES) return none;
    files[at].pos = 0;
    files[at].flags = flags;
    strcpy(files[at].name, name);
    strcpy(files[at].dir, dir);

    int ok = 0;
    if (enter(dir) == 0) {
        if (flags == AO_O_WRITE) ok = fs_create(name, "", 0) == 0;
        else ok = fs_read_at(name, 0, 0, 0) == 0 || (flags == AO_O_APPEND && fs_create(name, "", 0) == 0);
        fs_unlock();
    }
    if (ok) return (handle_t){ HANDLE_FILE, (int16_t)at };
    file_drop(at);
    return none;
}

/* The filesystem's lock also keeps the position: threads and children may share it. */
int file_read(int at, char* data, uint32_t len) {
    if (files[at].flags != AO_O_READ || enter(files[at].dir) != 0) return -1;
    int n = fs_read_at(files[at].name, files[at].pos, data, len);
    if (n > 0) files[at].pos += (uint32_t)n;
    fs_unlock();
    return n;
}

int file_write(int at, const char* data, uint32_t len) {
    if (files[at].flags == AO_O_READ || enter(files[at].dir) != 0) return -1;
    long pos = files[at].flags == AO_O_APPEND ? file_size(at) : (long)files[at].pos;    /* an append finds the end, undisturbed */
    int ok = pos >= 0 && len <= 0x7FFFFFFF - (uint32_t)pos && fs_write_at(files[at].name, (uint32_t)pos, data, len) == 0;
    if (ok) files[at].pos = (uint32_t)pos + len;
    fs_unlock();
    return ok ? (int)len : -1;
}

/* whence 0: from the start, 1: from the current place, 2: from the end. */
int file_seek(int at, int64_t offset, int whence) {
    if (whence < 0 || whence > 2 || enter(files[at].dir) != 0) return -1;
    int64_t base = whence == 0 ? 0 : whence == 1 ? (int64_t)files[at].pos : file_size(at), pos = -1;
    if (base >= 0 && offset >= -0x7FFFFFFF && offset <= 0x7FFFFFFF) pos = base + offset;
    if (pos > 0x7FFFFFFF) pos = -1;
    if (pos >= 0) files[at].pos = (uint32_t)pos;
    fs_unlock();
    return pos < 0 ? -1 : (int)pos;
}
