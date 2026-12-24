#include "vfs.h"
#include "string.h"
#include "entropy.h"

#define VFS_MAX_MOUNTS 8

typedef struct {
    char path[32];
    const vfs_ops_t* ops;
} mount_t;

static mount_t mounts[VFS_MAX_MOUNTS];
static int mount_count;

static int is_sep(char c) {
    return c == '/' || c == '\0';
}

void vfs_init(void) {
    mount_count = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        mounts[i].path[0] = '\0';
        mounts[i].ops = 0;
    }
}

int vfs_mount(const char* path, const vfs_ops_t* ops) {
    if (!path || !ops || path[0] != '/') return -1;

    int len = (int)strlen(path);
    if (len <= 0 || len >= (int)sizeof(mounts[0].path)) return -1;
    while (len > 1 && path[len - 1] == '/') len--;

    for (int i = 0; i < mount_count; i++) {
        if (strncmp(mounts[i].path, path, (size_t)len) == 0 && mounts[i].path[len] == '\0') {
            mounts[i].ops = ops;
            return 0;
        }
    }

    if (mount_count >= VFS_MAX_MOUNTS) return -1;
    strncpy(mounts[mount_count].path, path, (size_t)len);
    mounts[mount_count].path[len] = '\0';
    mounts[mount_count].ops = ops;
    mount_count++;
    return 0;
}

int vfs_mount_root(const vfs_ops_t* ops) {
    return vfs_mount("/", ops);
}

int vfs_umount(const char* path) {
    if (!path || path[0] != '/' || strcmp(path, "/") == 0) return -1;
    for (int i = 0; i < mount_count; i++) {
        if (strcmp(mounts[i].path, path) == 0) {
            for (int j = i; j < mount_count - 1; j++) mounts[j] = mounts[j + 1];
            mount_count--;
            mounts[mount_count].path[0] = '\0';
            mounts[mount_count].ops = 0;
            return 0;
        }
    }
    return -1;
}

static void append(char* buffer, uint32_t* pos, uint32_t max, const char* s) {
    while (*s && *pos + 1 < max) buffer[(*pos)++] = *s++;
}

int vfs_get_mounts(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    for (int i = 0; i < mount_count; i++) {
        append(buffer, &pos, max_size, mounts[i].path);
        append(buffer, &pos, max_size, " ");
        append(buffer, &pos, max_size, mounts[i].ops ? mounts[i].ops->name : "none");
        append(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

static const vfs_ops_t* resolve(const char* path, const char** subpath) {
    if (mount_count == 0) return 0;
    if (!path || path[0] == '\0' || path[0] != '/') {
        *subpath = path;
        return mounts[0].ops;
    }

    int best = -1;
    int best_len = -1;
    for (int i = 0; i < mount_count; i++) {
        int len = (int)strlen(mounts[i].path);
        if (len == 1) {
            if (best_len < 1) { best = i; best_len = 1; }
            continue;
        }
        if (strncmp(path, mounts[i].path, (size_t)len) == 0 && is_sep(path[len]) && len > best_len) {
            best = i;
            best_len = len;
        }
    }

    if (best < 0) return 0;
    if (best_len == 1) {
        *subpath = path[1] ? path + 1 : "";
    } else {
        *subpath = path[best_len] == '/' ? path + best_len + 1 : "";
    }
    return mounts[best].ops;
}

const char* vfs_get_root_type(void) {
    return mount_count > 0 && mounts[0].ops ? mounts[0].ops->name : "none";
}

/* Filesystems work in their current directory, one name at a time. For a path
 * with directories in it: go there, act on the last name, come back. */
typedef struct {
    const vfs_ops_t* ops;
    const char* name;               /* what to hand to ops */
    int moved;
    char back[FS_MAX_FILENAME];     /* the directory to return to */
} place_t;

/* chdir through the names in path[0..len). 0, or -1 at the first that fails. */
static int walk(const vfs_ops_t* ops, const char* path, size_t len) {
    char part[FS_MAX_FILENAME];
    for (size_t i = 0; i < len; ) {
        size_t n = 0;
        while (i + n < len && path[i + n] != '/') n++;
        if (n >= sizeof(part)) return -1;
        memcpy(part, path + i, n);
        part[n] = '\0';
        if (n && strcmp(part, ".") != 0 && ops->chdir(part) != 0) return -1;
        i += n + 1;
    }
    return 0;
}

static void go_back(const vfs_ops_t* ops, const char* dir) {
    ops->chdir("/");
    walk(ops, dir, strlen(dir));
}

/* Remembers the current directory and, for an absolute path, goes to the root.
 * -1 if this filesystem has no directories. */
static int leave_cwd(place_t* p, const char* path) {
    if (!p->ops->chdir || !p->ops->getcwd) return -1;
    strncpy(p->back, p->ops->getcwd(), sizeof(p->back) - 1);
    p->back[sizeof(p->back) - 1] = '\0';
    if (path[0] == '/' && p->ops->chdir("/") != 0) return -1;
    p->moved = 1;
    return 0;
}

static int open_path(const char* path, place_t* p) {
    const char* sub;
    p->ops = resolve(path, &sub);
    p->moved = 0;
    if (!p->ops) return -1;
    p->name = sub;
    if (!path) return 0;

    const char* last = sub;
    for (const char* c = sub; *c; c++) if (*c == '/') last = c + 1;
    if (path[0] != '/' && last == sub) return 0;
    if (leave_cwd(p, path) != 0) return last == sub ? 0 : -1;   /* /dev and /proc are flat */
    if (walk(p->ops, sub, (size_t)(last - sub)) != 0) {
        go_back(p->ops, p->back);
        return -1;
    }
    p->name = last;
    return 0;
}

static int close_path(place_t* p, int result) {
    if (p->moved) go_back(p->ops, p->back);
    return result;
}

int vfs_create(const char* path, const char* data, uint32_t size) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->create ? p.ops->create(p.name, data, size) : -1);
}

int vfs_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->read ? p.ops->read(p.name, buffer, size, max_size) : -1);
}

/* Whole-file stand-in for filesystems that only read and create whole files.
 * One shared buffer: the calls below run with interrupts off. */
static char whole_file[FS_MAX_FILESIZE];

static int read_at_in(const vfs_ops_t* ops, const char* sub, uint32_t offset, char* buffer, uint32_t len) {
    if (ops->read_at) return ops->read_at(sub, offset, buffer, len);
    if (!ops->read) return -1;
    uint64_t flags = arch_irq_save();
    uint32_t size = 0;
    int n = -1;
    if (ops->read(sub, whole_file, &size, sizeof(whole_file)) == 0) {
        n = offset >= size ? 0 : (int)(len < size - offset ? len : size - offset);
        if (n > 0) memcpy(buffer, whole_file + offset, (size_t)n);
    }
    arch_irq_restore(flags);
    return n;
}

int vfs_read_at(const char* path, uint32_t offset, char* buffer, uint32_t len) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, read_at_in(p.ops, p.name, offset, buffer, len));
}

static int write_at_in(const vfs_ops_t* ops, const char* sub, uint32_t offset, const char* data, uint32_t len) {
    if (ops->write_at) return ops->write_at(sub, offset, data, len);
    if (!ops->read || !ops->create) return -1;
    uint64_t flags = arch_irq_save();
    uint32_t size = 0;
    int r = -1;
    if (ops->read(sub, whole_file, &size, sizeof(whole_file)) == 0 && offset <= size && len <= sizeof(whole_file) - offset) {
        memcpy(whole_file + offset, data, len);
        if (offset + len > size) size = offset + len;
        r = ops->create(sub, whole_file, size);
    }
    arch_irq_restore(flags);
    return r;
}

int vfs_write_at(const char* path, uint32_t offset, const char* data, uint32_t len) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, write_at_in(p.ops, p.name, offset, data, len));
}

int vfs_delete(const char* path) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->delete ? p.ops->delete(p.name) : -1);
}

int vfs_list(fs_file_info_t** files, int* count) {
    const char* sub; const vfs_ops_t* ops = resolve("", &sub);
    return ops && ops->list ? ops->list(files, count) : -1;
}

int vfs_mkdir(const char* path) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->mkdir ? p.ops->mkdir(p.name) : -1);
}

int vfs_rmdir(const char* path) {
    place_t p;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->rmdir ? p.ops->rmdir(p.name) : -1);
}

int vfs_rename(const char* path, const char* name) {
    place_t p;
    if (!name || !*name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return -1;
    for (const char* c = name; *c; c++) if (*c == '/') return -1;
    if (open_path(path, &p) != 0) return -1;
    return close_path(&p, p.ops->rename ? p.ops->rename(p.name, name) : -1);
}

int vfs_chdir(const char* path) {
    place_t p;
    const char* sub;
    p.ops = resolve(path, &sub);
    p.moved = 0;
    if (!p.ops || !p.ops->chdir) return -1;
    const char* slash = sub;
    while (*slash && *slash != '/') slash++;
    if (!*slash && !(path && path[0] == '/')) return p.ops->chdir(sub);
    /* Several names: all of them, or stay where we were. */
    if (leave_cwd(&p, path) != 0) return -1;
    int r = walk(p.ops, sub, strlen(sub));
    if (r != 0) go_back(p.ops, p.back);
    return r;
}

const char* vfs_getcwd(void) {
    return mount_count > 0 && mounts[0].ops && mounts[0].ops->getcwd ? mounts[0].ops->getcwd() : "/";
}

void vfs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    if (mount_count > 0 && mounts[0].ops && mounts[0].ops->disk_info) {
        mounts[0].ops->disk_info(total_kb, used_kb, free_kb);
    } else {
        *total_kb = 0;
        *used_kb = 0;
        *free_kb = 0;
    }
}
