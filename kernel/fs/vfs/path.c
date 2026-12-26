/* Paths, and the current directory. */
#include "vfs_internal.h"
#include "utf8.h"

/* Puts dir and path together, without "." and "..". 0, or -1 if it is too long. */
static int join(char* out, int max, const char* dir, const char* path) {
    const char* parts[2] = { path[0] == '/' ? "" : dir, path };
    int n = 0;
    for (int k = 0; k < 2; k++) {
        for (const char* p = parts[k]; *p; ) {
            while (*p == '/') p++;
            int len = 0;
            while (p[len] && p[len] != '/') len++;
            if (len == 2 && p[0] == '.' && p[1] == '.') {
                while (n > 0 && out[--n] != '/') { }
            } else if (len && !(len == 1 && p[0] == '.')) {
                if (n + len + 2 > max) return -1;
                out[n++] = '/';
                memcpy(out + n, p, (size_t)len);
                n += len;
            }
            p += len;
        }
    }
    if (n == 0) out[n++] = '/';
    out[n] = '\0';
    return 0;
}

/* Damaged UTF-8 is no path: what it looks like could be another name than what the disk makes of it. */
static int is_text(const char* path) { return utf8_ok(path, (int)strlen(path)); }

int vfs_path_in(const char* dir, char* out, int max, const char* path) { return !is_text(path) ? -1 : join(out, max, dir, path); }
int vfs_full_path(char* out, int max, const char* path) { return vfs_path_in(vfs_getcwd(), out, max, path); }

/* /proc and /dev make up what they say. */
int vfs_may_keep(const char* path) {
    char full[FS_MAX_FILENAME];
    const char* sub;
    return vfs_full_path(full, sizeof full, path) == 0 && strcmp(full, path) == 0 && vfs_mounts[vfs_mount_of(path, &sub)].ops->read_at;
}

static int has_up(const char* path) {
    for (const char* p = path; *p; p++) if (p[0] == '.' && p[1] == '.' && vfs_is_sep(p[2]) && (p == path || p[-1] == '/')) return 1;
    return 0;
}

/* The mount path is in, or -1. *subpath is the rest: from the mount's root if *absolute, else from its
 * current directory. Only a path that leaves the current mount, or could, is looked at from the top. */
static int resolve(const char* path, const char** subpath, int* absolute) {
    static char full[2 * FS_MAX_FILENAME];
    if (vfs_mount_count == 0) return -1;
    *subpath = path;
    *absolute = 0;
    if (!path || !path[0]) return vfs_here;
    if (!is_text(path)) return -1;
    if (path[0] != '/') {
        if (join(full, sizeof full, vfs_getcwd(), path) != 0) return -1;
        path = full;
    }
    const char* sub;
    int i = vfs_mount_of(path, &sub);
    if (path != full || i != vfs_here || has_up(*subpath)) {
        *subpath = sub;
        *absolute = 1;
    }
    return i;
}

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

static int go_back(const vfs_ops_t* ops, const char* dir) {
    ops->chdir("/");
    return walk(ops, dir, strlen(dir));
}

/* Remembers the current directory and, for an absolute path, goes to the root.
 * -1 if this filesystem has no directories. */
static int leave_cwd(place_t* p, int absolute) {
    if (!p->ops->chdir || !p->ops->getcwd) return -1;
    strncpy(p->back, p->ops->getcwd(), sizeof(p->back) - 1);
    p->back[sizeof(p->back) - 1] = '\0';
    if (absolute && p->ops->chdir("/") != 0) return -1;
    p->moved = 1;
    return 0;
}

int vfs_open_path(const char* path, place_t* p) {
    const char* sub;
    int absolute, i = resolve(path, &sub, &absolute);
    if (i < 0) return -1;
    p->ops = vfs_ops_of(i);
    p->moved = 0;
    p->name = sub;
    if (!path) return 0;

    const char* last = sub;
    for (const char* c = sub; *c; c++) if (*c == '/') last = c + 1;
    if (!absolute && last == sub) return 0;
    if (leave_cwd(p, absolute) != 0) return last == sub ? 0 : -1;   /* /dev and /proc are flat */
    if (walk(p->ops, sub, (size_t)(last - sub)) != 0) {
        go_back(p->ops, p->back);
        return -1;
    }
    p->name = last;
    return 0;
}

int vfs_close_path(place_t* p, int result) {
    if (p->moved) go_back(p->ops, p->back);
    return result;
}

int vfs_chdir(const char* path) {
    place_t p;
    const char* sub;
    int absolute, i = resolve(path, &sub, &absolute);
    if (i < 0) return -1;
    p.ops = vfs_ops_of(i);
    p.moved = 0;
    if (!p.ops->chdir) return -1;
    const char* slash = sub;
    while (slash && *slash && *slash != '/') slash++;
    if (!absolute && (!slash || !*slash)) return p.ops->chdir(sub);
    /* Several names: all of them, or stay where we were. */
    if (leave_cwd(&p, absolute) != 0) return -1;
    int r = walk(p.ops, sub, strlen(sub));
    if (r != 0) go_back(p.ops, p.back);
    else vfs_here = i;
    return r;
}

int vfs_go(const char* dir) {
    const char* sub;
    if (vfs_mount_count == 0) return -1;
    int i = vfs_mount_of(dir, &sub);
    const vfs_ops_t* ops = vfs_ops_of(i);
    if (!ops->chdir) return -1;
    vfs_here = i;
    return go_back(ops, sub);
}

const char* vfs_getcwd(void) {
    static char full[sizeof vfs_mounts[0].path + FS_MAX_FILENAME];
    const vfs_ops_t* ops = vfs_ops_of(vfs_here);
    const char* dir = ops && ops->getcwd ? ops->getcwd() : "/";
    if (vfs_here == 0) return dir;
    strcpy(full, vfs_mounts[vfs_here].path);
    if (dir[1]) strcat(full, dir);
    return full;
}
