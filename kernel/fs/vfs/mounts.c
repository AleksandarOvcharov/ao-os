/* What is mounted where. */
#include "vfs_internal.h"

mount_t vfs_mounts[VFS_MAX_MOUNTS];
int vfs_mount_count;
int vfs_here;

int vfs_is_sep(char c) {
    return c == '/' || c == '\0';
}

void vfs_init(void) {
    vfs_mount_count = vfs_here = 0;
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        vfs_mounts[i].path[0] = '\0';
        vfs_mounts[i].ops = 0;
    }
}

int vfs_mount(const char* path, const vfs_ops_t* ops) {
    if (!path || !ops || path[0] != '/') return -1;

    int len = (int)strlen(path);
    if (len <= 0 || len >= (int)sizeof(vfs_mounts[0].path)) return -1;
    while (len > 1 && path[len - 1] == '/') len--;

    for (int i = 0; i < vfs_mount_count; i++) {
        if (strncmp(vfs_mounts[i].path, path, (size_t)len) == 0 && vfs_mounts[i].path[len] == '\0') {
            vfs_mounts[i].ops = ops;
            return 0;
        }
    }

    if (vfs_mount_count >= VFS_MAX_MOUNTS) return -1;
    strncpy(vfs_mounts[vfs_mount_count].path, path, (size_t)len);
    vfs_mounts[vfs_mount_count].path[len] = '\0';
    vfs_mounts[vfs_mount_count].ops = ops;
    vfs_mount_count++;
    return 0;
}

int vfs_mount_root(const vfs_ops_t* ops) {
    return vfs_mount("/", ops);
}

int vfs_umount(const char* path) {
    if (!path || path[0] != '/' || strcmp(path, "/") == 0) return -1;
    for (int i = 0; i < vfs_mount_count; i++) {
        if (strcmp(vfs_mounts[i].path, path) == 0) {
            if (vfs_here == i) vfs_here = 0;
            if (vfs_here > i) vfs_here--;
            for (int j = i; j < vfs_mount_count - 1; j++) vfs_mounts[j] = vfs_mounts[j + 1];
            vfs_mount_count--;
            vfs_mounts[vfs_mount_count].path[0] = '\0';
            vfs_mounts[vfs_mount_count].ops = 0;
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
    for (int i = 0; i < vfs_mount_count; i++) {
        append(buffer, &pos, max_size, vfs_mounts[i].path);
        append(buffer, &pos, max_size, " ");
        append(buffer, &pos, max_size, vfs_mounts[i].ops ? vfs_mounts[i].ops->name : "none");
        append(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

/* The filesystem of a mount, ready to be called. */
const vfs_ops_t* vfs_ops_of(int i) {
    if (i >= vfs_mount_count) return 0;
    const vfs_ops_t* ops = vfs_mounts[i].ops;
    if (ops->use) ops->use(ops->volume);
    return ops;
}

/* The mount an absolute path is in, and the rest of the path there. */
int vfs_mount_of(const char* path, const char** subpath) {
    int best = 0, best_len = 0;                     /* 0: "/" */
    for (int i = 1; i < vfs_mount_count; i++) {
        int len = (int)strlen(vfs_mounts[i].path);
        if (strncmp(path, vfs_mounts[i].path, (size_t)len) == 0 && vfs_is_sep(path[len]) && len > best_len) {
            best = i;
            best_len = len;
        }
    }
    *subpath = path[best_len] ? path + best_len + 1 : "";
    return best;
}

const char* vfs_get_root_type(void) {
    return vfs_mount_count > 0 && vfs_mounts[0].ops ? vfs_mounts[0].ops->name : "none";
}

void vfs_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    const vfs_ops_t* ops = vfs_ops_of(vfs_here);
    *total_kb = *used_kb = *free_kb = 0;
    if (ops && ops->disk_info) ops->disk_info(total_kb, used_kb, free_kb);
}
