#include "ramfs.h"
#include "vfs.h"
#include "string.h"
#include "klog.h"
#include "memory.h"
#include "pmm.h"

/* In-memory fallback filesystem, used when no FAT volume is found.
 * Entries form a tree through parent indices, so directories behave like
 * the FAT backend: names are single components relative to the cwd. */

static ramfs_file_t files[MAX_FILES];
static int cwd_index = RAMFS_ROOT;
static char cwd_path[FS_MAX_FILENAME] = "/";

/* A background process may be reading a file (SYS_OPEN) when the shell
 * replaces or deletes it, so swapping and copying contents is done with
 * interrupts off. */
#ifdef RAMFS_HOST_TEST
static uint64_t lock(void) { return 0; }
static void unlock(uint64_t flags) { (void)flags; }
#else
static uint64_t lock(void) {
    uint64_t flags;
    asm volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return flags;
}
static void unlock(uint64_t flags) {
    asm volatile("pushq %0; popfq" : : "r"(flags) : "memory", "cc");
}
#endif

/* Contents: small ones from the kernel's heap (1 MiB for everything), big ones in whole pages. */
#define BIG 0x10000

static uint64_t pages(uint32_t size) { return ((uint64_t)size + PAGE_SIZE - 1) / PAGE_SIZE; }

static char* take(uint32_t size) {
    return size > BIG ? (char*)(uintptr_t)pmm_alloc_pages(pages(size)) : kmalloc(size);
}

static void give_back(char* data, uint32_t size) {
    if (size > BIG) pmm_free_pages((uint64_t)(uintptr_t)data, pages(size));
    else kfree(data);
}

/* Listing handed out by ramfs_list(); rebuilt on every call. */
static fs_file_info_t list_buf[MAX_FILES + VFS_MAX_MOUNTS];

static int valid_name(const char* name) {
    if (!name || !*name) return 0;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
    if (strlen(name) >= MAX_FILENAME) return 0;
    for (const char* p = name; *p; p++) if (*p == '/') return 0;
    return 1;
}

/* Index of `name` inside the current directory, or -1. */
static int find(const char* name) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (files[i].used && files[i].parent == cwd_index && strcmp(files[i].name, name) == 0)
            return i;
    }
    return -1;
}

static int alloc_entry(const char* name, int is_dir) {
    for (int i = 0; i < MAX_FILES; i++) {
        if (!files[i].used) {
            memset(&files[i], 0, sizeof(files[i]));
            files[i].used = 1;
            files[i].is_directory = (uint8_t)is_dir;
            files[i].parent = cwd_index;
            strncpy(files[i].name, name, MAX_FILENAME - 1);
            return i;
        }
    }
    return -1;
}

void ramfs_init(void) {
    klog_info("Initializing RAM filesystem...");
    memset(files, 0, sizeof(files));
    cwd_index = RAMFS_ROOT;
    strcpy(cwd_path, "/");
    klog_info("RAM filesystem initialized");
}

int ramfs_create(const char* name, const char* data, uint32_t size) {
    if (size > RAMFS_MAX_BYTES || !valid_name(name)) return -1;

    int i = find(name);
    if (i >= 0 && files[i].is_directory) return -1;

    /* Get the new contents ready first: if memory runs out, an existing file
     * keeps what it had. */
    char* copy = 0;
    if (size) {
        uint64_t flags = lock();
        copy = take(size);
        unlock(flags);
        if (!copy) return -1;
        memcpy(copy, data, size);
    }

    uint64_t flags = lock();
    if (i < 0) i = alloc_entry(name, 0);
    if (i < 0) {
        give_back(copy, size);
        unlock(flags);
        return -1;
    }
    give_back(files[i].data, files[i].size);
    files[i].data = copy;
    files[i].size = size;
    unlock(flags);
    return 0;
}

int ramfs_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    uint64_t flags = lock();
    int i = find(name);
    int result = -1;
    if (i >= 0 && !files[i].is_directory) {
        *size = files[i].size;
        if (files[i].size <= max_size) {
            if (files[i].size) memcpy(buffer, files[i].data, files[i].size);
            result = 0;
        }
    }
    unlock(flags);
    return result;
}

/* Up to len bytes from offset: the count, 0 at the end, -1 if there is no such file. */
int ramfs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    uint64_t flags = lock();
    int i = find(name);
    int n = -1;
    if (i >= 0 && !files[i].is_directory) {
        n = offset >= files[i].size ? 0 : (int)(len < files[i].size - offset ? len : files[i].size - offset);
        if (n > 0) memcpy(buffer, files[i].data + offset, (size_t)n);
    }
    unlock(flags);
    return n;
}

/* Replaces bytes at offset (at most the end of the file) and adds what runs past it. */
int ramfs_write_at(const char* name, uint32_t offset, const char* data, uint32_t len) {
    uint64_t flags = lock();
    int i = find(name);
    if (i < 0 || files[i].is_directory || offset > files[i].size || len > RAMFS_MAX_BYTES - offset) {
        unlock(flags);
        return -1;
    }
    if (offset + len > files[i].size) {           /* grow: the old contents stay if memory runs out */
        char* bigger = take(offset + len);
        if (!bigger) {
            unlock(flags);
            return -1;
        }
        if (files[i].size) memcpy(bigger, files[i].data, files[i].size);
        give_back(files[i].data, files[i].size);
        files[i].data = bigger;
        files[i].size = offset + len;
    }
    if (len) memcpy(files[i].data + offset, data, len);
    unlock(flags);
    return 0;
}

int ramfs_delete(const char* name) {
    uint64_t flags = lock();
    int i = find(name);
    if (i < 0 || files[i].is_directory) {
        unlock(flags);
        return -1;
    }
    give_back(files[i].data, files[i].size);
    memset(&files[i], 0, sizeof(files[i]));
    unlock(flags);
    return 0;
}

int ramfs_list(fs_file_info_t** out, int* count) {
    int n = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!files[i].used || files[i].parent != cwd_index) continue;
        memset(&list_buf[n], 0, sizeof(list_buf[n]));
        strncpy(list_buf[n].name, files[i].name, FS_MAX_FILENAME - 1);
        list_buf[n].size = files[i].size;
        list_buf[n].used = 1;
        list_buf[n].is_directory = files[i].is_directory;
        n++;
    }
    *out = list_buf;
    *count = n;
    return 0;
}

int ramfs_mkdir(const char* name) {
    if (!valid_name(name) || find(name) >= 0) return -1;
    return alloc_entry(name, 1) >= 0 ? 0 : -1;
}

int ramfs_rmdir(const char* name) {
    int i = find(name);
    if (i < 0 || !files[i].is_directory) return -1;
    for (int j = 0; j < MAX_FILES; j++)
        if (files[j].used && files[j].parent == i) return -1;  /* not empty */
    memset(&files[i], 0, sizeof(files[i]));
    return 0;
}

int ramfs_rename(const char* from, const char* to) {
    uint64_t flags = lock();
    int i = find(from), taken = find(to);
    int ok = i >= 0 && valid_name(to) && (taken < 0 || taken == i);
    if (ok) {
        memset(files[i].name, 0, MAX_FILENAME);
        strncpy(files[i].name, to, MAX_FILENAME - 1);
    }
    unlock(flags);
    return ok ? 0 : -1;
}

int ramfs_chdir(const char* name) {
    if (!name || !*name || strcmp(name, "/") == 0) {
        cwd_index = RAMFS_ROOT;
        strcpy(cwd_path, "/");
        return 0;
    }
    if (strcmp(name, ".") == 0) return 0;
    if (strcmp(name, "..") == 0) {
        if (cwd_index == RAMFS_ROOT) return 0;
        cwd_index = files[cwd_index].parent;
        int n = (int)strlen(cwd_path);
        while (n > 1 && cwd_path[n - 1] != '/') cwd_path[--n] = '\0';
        if (n > 1) cwd_path[--n] = '\0';   /* drop the trailing '/' */
        return 0;
    }

    int i = find(name);
    if (i < 0 || !files[i].is_directory) return -1;
    int n = (int)strlen(cwd_path);
    if (n + 1 + (int)strlen(name) >= FS_MAX_FILENAME) return -1;
    cwd_index = i;
    if (n > 1) cwd_path[n++] = '/';
    strcpy(cwd_path + n, name);
    return 0;
}

const char* ramfs_getcwd(void) {
    return cwd_path;
}
