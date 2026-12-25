/* Files and folders, in whichever filesystem their path is. */
#include "vfs_internal.h"
#include "entropy.h"

int vfs_create(const char* path, const char* data, uint32_t size) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->create ? p.ops->create(p.name, data, size) : -1);
}

int vfs_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->read ? p.ops->read(p.name, buffer, size, max_size) : -1);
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
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, read_at_in(p.ops, p.name, offset, buffer, len));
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
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, write_at_in(p.ops, p.name, offset, data, len));
}

int vfs_delete(const char* path) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->delete ? p.ops->delete(p.name) : -1);
}

int vfs_rename(const char* path, const char* name) {
    place_t p;
    if (!name || !*name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return -1;
    for (const char* c = name; *c; c++) if (*c == '/') return -1;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->rename && *p.name ? p.ops->rename(p.name, name) : -1);
}

int vfs_list(fs_file_info_t** files, int* count) {
    const vfs_ops_t* ops = vfs_ops_of(vfs_here);
    if (!ops || !ops->list || ops->list(files, count) != 0) return -1;
    const char* dir = vfs_getcwd();
    size_t len = dir[1] ? strlen(dir) : 0;
    for (int i = 1; i < vfs_mount_count; i++) {
        const char* path = vfs_mounts[i].path;
        if (!vfs_mounts[i].ops->shown || strncmp(path, dir, len) != 0 || path[len] != '/') continue;
        const char* name = path + len + 1;
        int there = 0;
        for (const char* c = name; *c; c++) there |= *c == '/';        /* deeper */
        for (int k = 0; k < *count; k++) there |= strcmp((*files)[k].name, name) == 0;
        if (there) continue;
        fs_file_info_t* f = &(*files)[(*count)++];
        memset(f, 0, sizeof *f);
        strcpy(f->name, name);
        f->used = f->is_directory = 1;
    }
    return 0;
}

int vfs_mkdir(const char* path) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->mkdir ? p.ops->mkdir(p.name) : -1);
}

int vfs_rmdir(const char* path) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->rmdir ? p.ops->rmdir(p.name) : -1);
}

int vfs_get_access(const char* path, fs_access_t* a) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->get_access ? p.ops->get_access(p.name, a) : -1);
}

int vfs_set_access(const char* path, const fs_access_t* a) {
    place_t p;
    if (vfs_open_path(path, &p) != 0) return -1;
    return vfs_close_path(&p, p.ops->set_access ? p.ops->set_access(p.name, a) : -1);
}
