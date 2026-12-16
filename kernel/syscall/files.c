/* The file handle table and SYS_OPEN / SYS_READ / SYS_CLOSE. */
#include "syscall_internal.h"
#include "fs.h"

// Simple file handle table, shared across all processes (max 8 open files
// system-wide) but each slot is tagged with the process that owns it, so
// one process can't read/close a handle another process opened.
#define MAX_FD 8

static struct {
    char name[256];
    char data[16384];
    uint32_t size;
    uint32_t pos;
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

int sys_open(uint64_t name_addr) {
    const char* name = (const char*)(uintptr_t)name_addr;
    if (!name) return -1;
    if (user_str_len(name_addr) < 0) return -1;
    process_t* opener = process_get_current();
    if (!opener) return -1;
    /* Claim a slot before reading: syscalls are preemptible, so two
     * processes could otherwise pick the same free one. */
    int fd = -1;
    asm volatile("cli");
    for (int i = 0; i < MAX_FD && fd < 0; i++) {
        if (!fd_table[i].used) {
            fd_table[i].used = 1;
            fd_table[i].owner_pid = opener->pid;
            fd_table[i].size = 0;
            fd_table[i].pos = 0;
            fd = i;
        }
    }
    asm volatile("sti");
    if (fd < 0) return -1;
    uint32_t sz = 0;
    if (fs_read(name, fd_table[fd].data, &sz, sizeof(fd_table[fd].data)) != 0) {
        fd_table[fd].used = 0;
        return -1;
    }
    fd_table[fd].size = sz;
    int nlen = 0;
    while (name[nlen] && nlen < 255) { fd_table[fd].name[nlen] = name[nlen]; nlen++; }
    fd_table[fd].name[nlen] = '\0';
    return fd;
}

int sys_read(int fd, uint64_t addr, uint32_t len) {
        char* buf = (char*)(uintptr_t)addr;
        process_t* reader = process_get_current();
    if (fd < 0 || fd >= MAX_FD || !fd_table[fd].used || !buf) return -1;
    if (!reader || fd_table[fd].owner_pid != reader->pid) return -1;
    if (len > 0 && !user_out_ok(addr, len)) return -1;
    if (fd_table[fd].pos >= fd_table[fd].size) return 0;
    uint32_t remaining = fd_table[fd].size - fd_table[fd].pos;
    if (len > remaining) len = remaining;
    for (uint32_t i = 0; i < len; i++)
        buf[i] = fd_table[fd].data[fd_table[fd].pos + i];
    fd_table[fd].pos += len;
    return (int)len;
}

int sys_close(int fd) {
        process_t* closer = process_get_current();
    if (fd < 0 || fd >= MAX_FD || !fd_table[fd].used) return -1;
    if (!closer || fd_table[fd].owner_pid != closer->pid) return -1;
    fd_table[fd].used = 0;
    return 0;
}
