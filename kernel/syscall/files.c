/* The file handle table and the file syscalls. */
#include "syscall_internal.h"
#include "fs.h"
#include "entropy.h"
#include "string.h"

/* One table for all processes; each slot remembers the process that opened it,
 * so one process can't use another's handle. A handle is a file name, the
 * directory it was opened in and a position: reads go straight to the
 * filesystem, so a file may be any size. */
#define MAX_FD 32
#define MAX_FD_EACH 8          /* for one process, so that it cannot take them all */

static struct {
    char name[FS_MAX_FILENAME];
    char dir[FS_MAX_FILENAME];
    uint32_t pos;
    uint32_t flags;
    int used;
    uint64_t owner_pid;
} fd_table[MAX_FD];

void fd_table_init(void) {
    for (int i = 0; i < MAX_FD; i++) {
        fd_table[i].used = 0;
        fd_table[i].pos = 0;
        fd_table[i].owner_pid = 0;
    }
}

void syscall_close_process_fds(uint64_t pid) {
    for (int i = 0; i < MAX_FD; i++) {
        if (fd_table[i].used && fd_table[i].owner_pid == pid) {
            fd_table[i].used = 0;
        }
    }
}

/* The filesystem has one current directory, the shell's. A program's calls run
 * in the program's own: take the filesystem, go there, and go back in leave(). */
static char shell_dir[FS_MAX_FILENAME];

/* Moves the filesystem to dir, one name at a time. 0, or -1 if a step fails
 * (the directory was removed or renamed since). */
static int go_to(const char* dir) {
    char now[FS_MAX_FILENAME];
    fs_cwd_into(now, sizeof(now));
    if (strcmp(now, dir) == 0) return 0;
    fs_chdir("/");
    char part[FS_MAX_FILENAME];
    while (*dir) {
        while (*dir == '/') dir++;
        size_t n = 0;
        while (dir[n] && dir[n] != '/') n++;
        if (n == 0) break;
        memcpy(part, dir, n);
        part[n] = '\0';
        if (fs_chdir(part) != 0) return -1;
        dir += n;
    }
    return 0;
}

static void leave(void) {
    if (go_to(shell_dir) != 0) fs_chdir("/");      /* never leave the shell in a stray place */
    fs_unlock();
}

/* Takes the filesystem and goes to dir. On -1 nothing is held and no call was made. */
static int enter(const char* dir) {
    fs_lock();
    fs_cwd_into(shell_dir, sizeof(shell_dir));
    if (go_to(dir) != 0) {
        leave();
        return -1;
    }
    return 0;
}

/* The calling process's handle fd, or 0. */
static int owned(int fd) {
    process_t* p = process_get_current();
    return fd >= 0 && fd < MAX_FD && fd_table[fd].used && p && fd_table[fd].owner_pid == p->pid;
}

/* Size of the file, or -1 if there is none. fs_read() reports the size of a
 * file that does not fit in a zero-byte buffer. */
static long file_size(int fd) {
    uint32_t size = 0xFFFFFFFF;
    if (enter(fd_table[fd].dir) != 0) return -1;
    int r = fs_read(fd_table[fd].name, 0, &size, 0);
    leave();
    return r == 0 || size != 0xFFFFFFFF ? (long)size : -1;
}

int sys_open(uint64_t name_addr, uint32_t flags) {
    const char* name = (const char*)(uintptr_t)name_addr;
    if (!name || flags > AO_O_APPEND) return -1;
    long nlen = user_str_len(name_addr);
    if (nlen < 0 || nlen >= FS_MAX_FILENAME) return -1;
    process_t* opener = process_get_current();
    if (!opener) return -1;
    /* Claim a slot first: syscalls are preemptible, so two processes could
     * otherwise pick the same free one. */
    int fd = -1, has = 0;
    uint64_t irq = arch_irq_save();
    for (int i = 0; i < MAX_FD; i++) has += fd_table[i].used && fd_table[i].owner_pid == opener->pid;
    for (int i = 0; i < MAX_FD && fd < 0 && has < MAX_FD_EACH; i++) {
        if (!fd_table[i].used) {
            fd_table[i].used = 1;
            fd_table[i].owner_pid = opener->pid;
            fd_table[i].pos = 0;
            fd_table[i].flags = flags;
            fd = i;
        }
    }
    arch_irq_restore(irq);
    if (fd < 0) return -1;
    memcpy(fd_table[fd].name, name, (size_t)nlen + 1);
    strcpy(fd_table[fd].dir, opener->cwd);
    int ok;
    if (enter(opener->cwd) != 0) { fd_table[fd].used = 0; return -1; }
    if (flags == AO_O_WRITE) ok = fs_create(name, "", 0) == 0;
    else if (fs_read_at(name, 0, 0, 0) == 0) ok = 1;            /* exists */
    else ok = flags == AO_O_APPEND && fs_create(name, "", 0) == 0;
    leave();
    if (!ok) { fd_table[fd].used = 0; return -1; }
    return fd;
}

int sys_read(int fd, uint64_t addr, uint32_t len) {
    if (!owned(fd) || fd_table[fd].flags != AO_O_READ || !addr) return -1;
    if (len > 0 && !user_out_ok(addr, len)) return -1;
    if (enter(fd_table[fd].dir) != 0) return -1;
    int n = fs_read_at(fd_table[fd].name, fd_table[fd].pos, (char*)(uintptr_t)addr, len);
    leave();
    if (n > 0) fd_table[fd].pos += (uint32_t)n;
    return n;
}

int sys_fwrite(int fd, uint64_t addr, uint32_t len) {
    if (!owned(fd) || fd_table[fd].flags == AO_O_READ || !addr) return -1;
    if (len > 0 && !user_buf_ok(addr, len)) return -1;
    fs_lock();                      /* an append finds the end and writes there, undisturbed */
    int r = -1;
    long size = fd_table[fd].flags == AO_O_APPEND ? file_size(fd) : 0;
    if (size >= 0 && len <= 0x7FFFFFFF - (fd_table[fd].flags == AO_O_APPEND ? (uint32_t)size : fd_table[fd].pos)) {
        if (fd_table[fd].flags == AO_O_APPEND) fd_table[fd].pos = (uint32_t)size;
        if (enter(fd_table[fd].dir) == 0) {
            r = fs_write_at(fd_table[fd].name, fd_table[fd].pos, (const char*)(uintptr_t)addr, len);
            leave();
        }
    }
    fs_unlock();
    if (r != 0) return -1;
    fd_table[fd].pos += len;
    return (int)len;
}

/* A whole file at once. The filesystem frees the old contents only when the new ones are in place. */
int sys_write_file(uint64_t name_addr, uint64_t addr, uint32_t len) {
    process_t* p = process_get_current();
    if (!p || user_str_len(name_addr) < 0 || !user_buf_ok(addr, len)) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_create((const char*)(uintptr_t)name_addr, (const char*)(uintptr_t)addr, len);
    leave();
    return r == 0 ? 0 : -1;
}

/* whence 0: from the start, 1: from the current place, 2: from the end. */
int sys_seek(int fd, int64_t offset, int whence) {
    if (!owned(fd) || whence < 0 || whence > 2) return -1;
    int64_t base = 0;
    if (whence == 1) base = fd_table[fd].pos;
    if (whence == 2) {
        long size = file_size(fd);
        if (size < 0) return -1;
        base = size;
    }
    int64_t pos = base + offset;
    if (pos < 0 || pos > 0x7FFFFFFF) return -1;
    fd_table[fd].pos = (uint32_t)pos;
    return (int)pos;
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
        ao_dirent_t* out = (ao_dirent_t*)(uintptr_t)out_addr;
        r = 0;
        for (; r < (int)count && index + (uint32_t)r < (uint32_t)total; r++) {
            fs_file_info_t* e = &list[index + (uint32_t)r];
            strncpy(out[r].name, e->name, sizeof(out[r].name) - 1);
            out[r].name[sizeof(out[r].name) - 1] = '\0';
            out[r].size = e->size;
            out[r].is_dir = e->is_directory;
        }
    }
    leave();
    return r;
}

int sys_mkdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    if (!p || user_str_len(name_addr) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_mkdir((const char*)(uintptr_t)name_addr);
    leave();
    return r;
}

int sys_unlink(uint64_t name_addr) {
    process_t* p = process_get_current();
    if (!p || user_str_len(name_addr) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_delete((const char*)(uintptr_t)name_addr);
    leave();
    return r;
}

int sys_rmdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    if (!p || user_str_len(name_addr) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_rmdir((const char*)(uintptr_t)name_addr);
    leave();
    return r;
}

/* One step at a time: a name, ".." or "/". */
int sys_chdir(uint64_t name_addr) {
    process_t* p = process_get_current();
    if (!p || user_str_len(name_addr) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_chdir((const char*)(uintptr_t)name_addr);
    if (r == 0) {
        fs_cwd_into(p->cwd, sizeof(p->cwd));
    }
    leave();
    return r;
}

int sys_getcwd(uint64_t addr, uint32_t len) {
    process_t* p = process_get_current();
    uint32_t n = p ? (uint32_t)strlen(p->cwd) : 0;
    if (!p || len == 0 || n + 1 > len || !user_out_ok(addr, n + 1)) return -1;
    memcpy((char*)(uintptr_t)addr, p->cwd, n + 1);
    return (int)n;
}

int sys_close(int fd) {
    if (!owned(fd)) return -1;
    fd_table[fd].used = 0;
    return 0;
}

int sys_rename(uint64_t path_addr, uint64_t name_addr) {
    process_t* p = process_get_current();
    if (!p || user_str_len(path_addr) < 0 || user_str_len(name_addr) < 0) return -1;
    if (enter(p->cwd) != 0) return -1;
    int r = fs_rename((const char*)(uintptr_t)path_addr, (const char*)(uintptr_t)name_addr);
    leave();
    return r;
}

int sys_disk(uint64_t total_addr, uint64_t free_addr) {
    uint32_t total, used, spare;
    if (!user_out_ok(total_addr, sizeof total) || !user_out_ok(free_addr, sizeof spare)) return -1;
    fs_get_disk_info(&total, &used, &spare);
    *(uint32_t*)(uintptr_t)total_addr = total;
    *(uint32_t*)(uintptr_t)free_addr = spare;
    return 0;
}
