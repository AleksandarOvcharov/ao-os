#ifndef AO_FILES_H
#define AO_FILES_H

/* Files and folders */

#include "ao/base.h"

// Files
static inline int ao_open(const char* name) {
    return syscall(SYS_OPEN, (uintptr_t)name, 0, 0);
}

static inline int ao_read(int fd, char* buf, uint32_t len) {
    return syscall(SYS_READ, (uint64_t)fd, (uintptr_t)buf, len);
}

/* ao_open() reads; this one takes AO_O_READ, AO_O_WRITE or AO_O_APPEND. */
static inline int ao_open_mode(const char* name, uint32_t flags) {
    return syscall(SYS_OPEN, (uintptr_t)name, flags, 0);
}

/* Writes at the file's position (AO_O_APPEND: at the end), replacing or adding bytes; len, or -1. */
static inline int ao_fwrite(int fd, const char* buf, uint32_t len) {
    return syscall(SYS_FWRITE, (uint64_t)fd, (uintptr_t)buf, len);
}

/* Makes data the whole contents of a file. 0, or -1: then a file that was there is as it was. */
static inline int ao_write_file(const char* name, const void* data, uint32_t len) {
    return syscall(SYS_WRITE_FILE, (uintptr_t)name, (uintptr_t)data, len);
}

/* Moves the read or write position: whence 0 = from the start, 1 = from here,
 * 2 = from the end. Returns the new position. A write cannot start past the end. */
static inline int ao_seek(int fd, long offset, int whence) {
    return syscall(SYS_SEEK, (uint64_t)fd, (uint64_t)offset, (uint64_t)whence);
}

/* Entries index... of the current directory, up to count (at most 64) at once:
 * how many were filled in, 0 past the end. One call per batch is much faster
 * than one per entry on a big directory. */
static inline int ao_readdir_n(uint32_t index, ao_dirent_t* out, uint32_t count) {
    return syscall(SYS_READNAMES, index, (uintptr_t)out, count);
}

static inline int ao_readdir(uint32_t index, ao_dirent_t* out) {
    return ao_readdir_n(index, out, 1);
}

static inline int ao_mkdir(const char* name) {
    return syscall(SYS_MKDIR, (uintptr_t)name, 0, 0);
}

/* Deletes an empty folder. */
static inline int ao_rmdir(const char* name) {
    return syscall(SYS_RMDIR, (uintptr_t)name, 0, 0);
}

static inline int ao_unlink(const char* name) {
    return syscall(SYS_UNLINK, (uintptr_t)name, 0, 0);
}

/* Gives a file or folder a new name in the folder it is in; -1 if there is one with that name. */
static inline int ao_rename(const char* path, const char* name) {
    return syscall(SYS_RENAME, (uintptr_t)path, (uintptr_t)name, 0);
}

/* The size of the disk with the current directory and what is free there, in KB. A live system has its files in
 * memory: both are 0 then. */
static inline int ao_disk(uint32_t* total_kb, uint32_t* free_kb) {
    return syscall(SYS_DISK, (uintptr_t)total_kb, (uintptr_t)free_kb, 0);
}

/* This program's own current directory (it starts as the parent's). */
static inline int ao_chdir(const char* name) {
    return syscall(SYS_CHDIR, (uintptr_t)name, 0, 0);
}

static inline int ao_getcwd(char* buf, uint32_t len) {
    return syscall(SYS_GETCWD, (uintptr_t)buf, len, 0);
}

static inline int ao_close(int fd) {
    return syscall(SYS_CLOSE, (uint64_t)fd, 0, 0);
}

#endif
