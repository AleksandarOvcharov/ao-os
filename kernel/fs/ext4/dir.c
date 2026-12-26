/* Names: directories, the current one, and symbolic links. */
#include "ext4_internal.h"
#include "utf8.h"
#include "vfs.h"

#define MAX_LIST  512
#define MAX_LINKS 16                            /* on the way to one file; more are a circle */

typedef struct { uint32_t inode; uint16_t len; uint8_t name_len, kind; } entry_t;

/* The block that a walk_t is in stays in memory: everything here runs under fs_lock(). */
static uint8_t block[MAX_BLOCK];

/* The next name; what is no text in it is a '?'. 1, 0 at the end, -1: damaged. */
static int next_name(walk_t* w, uint32_t* number, char name[FS_MAX_FILENAME]) {
    while (w->at < w->node.size) {
        uint32_t in = (uint32_t)(w->at % vol->block_size);
        entry_t e;
        if (!in && inode_data(&w->node, w->at, block, vol->block_size) != 0) return -1;
        memcpy(&e, block + in, sizeof e);
        if (e.len < 8 || e.len % 4 || e.len > vol->block_size - in || e.name_len + 8u > e.len) return -1;
        w->before = in ? (uint32_t)(w->at - w->here) : 0;
        w->here = w->at;
        w->at += e.len;
        if (!e.inode || !e.name_len) continue;
        const char* raw = (const char*)block + in + 8;
        int n = 0;
        uint32_t u;
        for (int i = 0, k; i < e.name_len; i += k) {
            k = utf8_next(raw + i, e.name_len - i, &u);
            if (!utf8_is_text(u) || u == '/' || !utf8_ok(raw + i, k)) name[n++] = '?';
            else for (int j = 0; j < k; j++) name[n++] = raw[i + j];
        }
        name[n] = '\0';
        *number = e.inode;
        return 1;
    }
    return 0;
}

static int open_dir(uint32_t number, walk_t* w) {
    w->at = w->here = w->before = 0;
    return inode_read(number, &w->node) == 0 && (w->node.mode & MODE_KIND) == MODE_DIR && w->node.size % vol->block_size == 0 &&
           w->node.size / vol->block_size <= vol->blocks ? 0 : -1;
}

int name_find(uint32_t dir, const char* name, size_t len, uint32_t* number, walk_t* w) {
    char there[FS_MAX_FILENAME];
    if (open_dir(dir, w) != 0 || !inode_may(&w->node, MAY_ENTER)) return -1;
    while (next_name(w, number, there) == 1) if (strlen(there) == len && memcmp(there, name, len) == 0) return 0;
    return -1;
}

int path_find(const char* path, uint32_t* number, inode_t* node) {
    static char rest[2 * FS_MAX_FILENAME], link[sizeof rest];
    uint32_t dir = vol->dir;
    walk_t w;
    int links = 0;
    if (!path || strlen(path) >= FS_MAX_FILENAME) return -1;
    strcpy(rest, path);
    for (char* p = rest; ; ) {
        if (*p == '/') dir = ROOT_INODE;        /* only at the start of the path or of a link */
        while (*p == '/') p++;
        size_t len = 0;
        while (p[len] && p[len] != '/') len++;
        if (!len) { *number = dir; return inode_read(dir, node); }
        if (name_find(dir, p, len, number, &w) != 0 || inode_read(*number, node) != 0) return -1;
        p += len;
        while (*p == '/') p++;
        if ((node->mode & MODE_KIND) != MODE_LINK) {
            if (!*p) return 0;
            dir = *number;
            continue;
        }
        size_t left = strlen(p), n = (size_t)node->size;
        if (++links > MAX_LINKS || !node->size || node->size >= FS_MAX_FILENAME || n + left + 2 > sizeof rest) return -1;
        if (n < sizeof node->map) memcpy(link, node->map, n);
        else if (inode_data(node, 0, link, (uint32_t)n) != 0) return -1;
        link[n] = '\0';
        n = strlen(link);
        if (left) link[n++] = '/';
        memcpy(link + n, p, left + 1);
        strcpy(rest, link);
        p = rest;
    }
}

int ext4_list(fs_file_info_t** files, int* count) {
    static fs_file_info_t list[MAX_LIST + VFS_MAX_MOUNTS];
    static uint32_t numbers[MAX_LIST];
    walk_t w;
    int n = 0, r = 0;
    if (open_dir(vol->dir, &w) != 0 || !inode_may(&w.node, MAY_READ)) return -1;
    while (n < MAX_LIST && (r = next_name(&w, &numbers[n], list[n].name)) == 1)
        if (strcmp(list[n].name, ".") != 0 && strcmp(list[n].name, "..") != 0) n++;
    if (r < 0 && !n) return -1;
    for (int i = 0; i < n; i++) {
        inode_t node;
        uint32_t number = numbers[i];
        int ok = inode_read(number, &node) == 0;
        if (ok && (node.mode & MODE_KIND) == MODE_LINK) ok = path_find(list[i].name, &number, &node) == 0;     /* as what it leads to */
        list[i].used = 1;
        list[i].is_directory = ok && (node.mode & MODE_KIND) == MODE_DIR;
        list[i].size = !ok || list[i].is_directory ? 0 : node.size > 0xFFFFFFFF ? 0xFFFFFFFF : (uint32_t)node.size;
    }
    *files = list;
    *count = n;
    return 0;
}

int ext4_chdir(const char* name) {
    uint32_t number;
    inode_t node;
    if (!name || !*name || strcmp(name, "/") == 0) { vol->dir = ROOT_INODE; strcpy(vol->cwd, "/"); return 0; }
    size_t n = strlen(vol->cwd), len = strlen(name);
    int up = strcmp(name, "..") == 0;
    if ((!up && n + len + 2 > sizeof vol->cwd) || path_find(name, &number, &node) != 0 || (node.mode & MODE_KIND) != MODE_DIR || !inode_may(&node, MAY_ENTER)) return -1;
    vol->dir = number;
    if (up) {
        while (n > 1 && vol->cwd[n - 1] != '/') n--;
        vol->cwd[n > 1 ? n - 1 : 1] = '\0';
    } else {
        if (n > 1) vol->cwd[n++] = '/';
        strcpy(vol->cwd + n, name);
    }
    return 0;
}

const char* ext4_getcwd(void) { return vol->cwd; }
