/* Creating, writing, renaming and deleting. Each call is one change to the file system or several, and after each of them
 * all is in order. What takes several is done on an inode without a name, an "orphan": the superblock has its number, so
 * that after a power cut it is found and given back. */
#include "ext4_internal.h"

#define PIECE 65536u                            /* bytes written in one change */
#define MOST_LINKS 65000

static void set_owner(uint8_t* raw, uint32_t user, uint32_t group) {
    put16(raw + I_UID, user);
    put16(raw + I_UID_HIGH, user >> 16);
    put16(raw + I_GID, group);
    put16(raw + I_GID_HIGH, group >> 16);
}

/* A new inode, not yet in any directory. */
static int make(uint32_t dir, int mode, node_t* n) {
    uint64_t block;
    uint32_t at, number = inode_take(dir, (mode & MODE_KIND) == MODE_DIR), time = now();
    node_t parent;
    if (!number || node_open(dir, &parent) != 0 || inode_place(number, &block, &at) != 0 || !(n->raw = change(block))) return -1;
    n->raw += at;
    n->number = number;
    uint8_t* raw = n->raw;
    uint32_t generation = get32(raw + I_GENERATION) + 1;                        /* another file than the one that had this number */
    memset(raw, 0, vol->inode_size);
    put16(raw + I_MODE, (uint32_t)mode);
    inode_t above;
    inode_parse(parent.raw, &above);
    set_owner(raw, vol->guarded ? fs_user() : above.user, vol->guarded ? fs_user() : above.group);
    for (int i = I_ATIME; i <= I_MTIME; i += 4) put32(raw + i, time);
    put32(raw + I_GENERATION, generation);
    put32(raw + I_FLAGS, FLAG_EXTENTS);
    put32(raw + I_MAP, 0xF30A);
    put16(raw + I_MAP + 4, 4);
    if (vol->inode_size > 128) { put16(raw + I_EXTRA, 32); put32(raw + I_MADE, time); }
    return 0;
}

static void touch(node_t* n, int written) {
    uint32_t time = now();
    if (written) put32(n->raw + I_MTIME, time);
    put32(n->raw + I_CTIME, time);
    if (vol->inode_size > 128 && get16(n->raw + I_EXTRA) >= 12) {
        put32(n->raw + I_CTIME_EXTRA, 0);
        if (written) put32(n->raw + I_CTIME_EXTRA + 4, 0);
    }
    node_seal(n);
}

/* Only one at a time, so their list never has a second. */
static int set_orphan(uint32_t number) {
    uint8_t* s = super_change();
    if (!s) return -1;
    put32(s + S_ORPHAN, number);
    return 0;
}

/* Gives an orphan's blocks back, the last ones first, and then itself. */
static int give_back(uint32_t number) {
    node_t n;
    for (;;) {
        int r = 1;
        if (node_open(number, &n) != 0) return -1;
        inode_t was;
        inode_parse(n.raw, &was);
        if (was.flags & FLAG_EXTENTS) while (r == 1 && !change_large()) r = node_cut(&n);
        else r = 0;                             /* a short link, with its text in the inode */
        if (r < 0) return -1;
        if (r == 0) {
            put32(n.raw + I_SIZE, 0);
            put32(n.raw + I_SIZE_HIGH, 0);
            put32(n.raw + I_DTIME, now());
            node_seal(&n);
            return inode_give(number, (was.mode & MODE_KIND) == MODE_DIR) == 0 && set_orphan(0) == 0 ? commit() : -1;
        }
        node_seal(&n);
        if (commit() != 0) return -1;
    }
}

/* What went wrong in memory is forgotten; what is on the disk stays in order. */
static int fail(void) { forget(); return -1; }

static int release(uint32_t number) {
    if (give_back(number) == 0) return 0;
    vol->writable = 0;                          /* it is still the orphan, and there is no place for another */
    return fail();
}

/* Linux's own file of orphans must be empty. */
static int no_list(const uint8_t* s) {
    static uint8_t b[MAX_BLOCK];
    inode_t list;
    if (inode_read(get32(s + S_ORPHAN_FILE), &list) != 0 || list.size > 0x7FFFFFFF || list.size % vol->block_size) return -1;
    for (uint64_t at = 0; at < list.size; at += vol->block_size) {
        if (inode_data(&list, at, b, vol->block_size) != 0) return -1;
        for (uint32_t i = 0; i < vol->block_size - 8; i++) if (b[i]) return -1;         /* shortcut: read only until Linux has given them back; when it annoys */
    }
    uint8_t* super = super_change();
    if (!super) return -1;
    put32(super + S_RO_COMPAT, get32(super + S_RO_COMPAT) & ~ORPHANS_LISTED);
    return commit();
}

int orphan_finish(void) {
    uint8_t s[1024];
    if (super_read(s) != 0 || (get32(s + S_RO_COMPAT) & ORPHANS_LISTED && no_list(s) != 0)) return fail();
    uint32_t number = get32(s + S_ORPHAN);
    if (!number) return 0;
    node_t n;
    if (node_open(number, &n) != 0 || get16(n.raw + I_LINKS) || get32(n.raw + I_DTIME)) return fail();         /* Linux has more kinds, and lists of them */
    return release(number);
}

static int find_here(const char* name, uint32_t* number) {
    walk_t w;
    return name && *name && strcmp(name, ".") != 0 && strcmp(name, "..") != 0 ? name_find(vol->dir, name, strlen(name), number, &w) : -1;
}

/* Names in the current directory. */
static int may_change_here(void) {
    inode_t dir;
    return vol->writable && inode_read(vol->dir, &dir) == 0 && inode_may(&dir, MAY_WRITE | MAY_ENTER);
}

/* Extended attributes in a block of their own may have several owners. */
static int has_attributes(const node_t* n) { return get32(n->raw + I_ATTRIBUTES) || get16(n->raw + I_ATTRIBUTES_HIGH); }

int ext4_create(const char* name, const char* data, uint32_t size) {
    uint32_t number = 0, here;
    inode_t old;
    node_t n, file;
    if (!vol->writable || size > 0x7FFFFFFF || !name || !*name) return -1;
    int there = path_find(name, &number, &old) == 0;
    if (there ? (old.mode & MODE_KIND) != MODE_FILE || !(old.flags & FLAG_EXTENTS) || !inode_may(&old, MAY_WRITE) : !may_change_here() || find_here(name, &here) == 0 || strcmp(name, "..") == 0) return -1;

    if (make(vol->dir, MODE_FILE | 0644, &n) != 0) return fail();
    node_seal(&n);
    int kept = 0;                               /* it is on the disk, as an orphan */
    uint32_t temporary = n.number;
    for (uint32_t at = 0; at < size; ) {
        uint32_t len = size - at < PIECE ? size - at : PIECE;
        if (node_grow(&n, (const uint8_t*)data + at, len) != 0) goto failed;
        node_seal(&n);
        at += len;
        if (at == size && !change_large()) break;
        if (set_orphan(temporary) != 0 || commit() != 0) goto failed;
        kept = 1;
        if (node_open(temporary, &n) != 0) goto failed;
    }
    if (there) {                                /* the old file gets the new contents, and the orphan its old ones */
        if (node_open(number, &file) != 0 || node_swap(&file, &n) != 0 || set_orphan(temporary) != 0) goto failed;
        touch(&file, 1);
        node_seal(&n);
        if (commit() != 0) return fail();
        return release(temporary);
    }
    put16(n.raw + I_LINKS, 1);
    node_seal(&n);
    if (entry_add(vol->dir, name, temporary, 1) != 0 || set_orphan(0) != 0) goto failed;
    return commit() == 0 ? 0 : fail();
failed:
    forget();
    if (kept && vol->writable) release(temporary);
    return -1;
}

int ext4_write_at(const char* name, uint32_t offset, const char* data, uint32_t len) {
    uint32_t number, run, bs = vol->block_size, done = 0;
    inode_t file;
    node_t n;
    if (!vol->writable || path_find(name, &number, &file) != 0 || (file.mode & MODE_KIND) != MODE_FILE || !inode_may(&file, MAY_WRITE) || offset > file.size || file.size + len > 0x7FFFFFFF) return -1;
    uint32_t over = file.size - offset < len ? (uint32_t)(file.size - offset) : len;
    if (node_open(number, &n) != 0 || !(file.flags & FLAG_EXTENTS)) return fail();
    for (int write = 0; write < 2; write++)     /* first only looking: there may be a hole */
        for (done = 0; done < over; ) {
            uint32_t in = (offset + done) % bs, bytes = over - done;
            uint64_t block;
            if (inode_map(&file, (offset + done) / bs, &block, &run) != 0 || !block) return fail();    /* shortcut: holes are not filled; when a program needs it */
            if ((uint64_t)run * bs - in < bytes) bytes = run * bs - in;
            if (write && block_write(block, in, data + done, bytes) != 0) return fail();
            done += bytes;
        }
    do {
        uint32_t bytes = len - done < PIECE ? len - done : PIECE;
        if (node_open(number, &n) != 0 || node_grow(&n, (const uint8_t*)data + done, bytes) != 0) return fail();
        touch(&n, 1);
        if (commit() != 0) return -1;
        done += bytes;
    } while (done < len);
    return 0;
}

/* The name goes, and with the last one the file. */
static int remove(const char* name, int dir) {
    uint32_t number;
    node_t n, parent;
    if (!may_change_here() || find_here(name, &number) != 0) return -1;
    if (node_open(number, &n) != 0 || ((get16(n.raw + I_MODE) & MODE_KIND) == MODE_DIR) != dir || (dir && dir_empty(number) != 0)) return fail();
    uint32_t links = get16(n.raw + I_LINKS);
    if (!links) return fail();
    int last = dir || links == 1;
    if (last) {
        inode_t file;
        inode_parse(n.raw, &file);
        int short_link = (file.mode & MODE_KIND) == MODE_LINK && file.size < sizeof file.map;
        if (has_attributes(&n) || (!(file.flags & FLAG_EXTENTS) && !short_link && get32(n.raw + I_SECTORS)) || set_orphan(number) != 0) return fail();
        put32(n.raw + I_DTIME, 0);              /* there: the next orphan */
    }
    put16(n.raw + I_LINKS, last ? 0 : links - 1);
    touch(&n, 0);
    if (entry_remove(vol->dir, name) != 0) return fail();
    if (dir) {
        if (node_open(vol->dir, &parent) != 0) return fail();
        if (get16(parent.raw + I_LINKS) > 2) put16(parent.raw + I_LINKS, get16(parent.raw + I_LINKS) - 1);     /* 1: too many to count */
        node_seal(&parent);
    }
    if (commit() != 0) return -1;
    return last ? release(number) : 0;
}

int ext4_delete(const char* name) { return remove(name, 0); }
int ext4_rmdir(const char* name) { return remove(name, 1); }

int ext4_mkdir(const char* name) {
    uint32_t number;
    node_t n, parent;
    if (!may_change_here() || !name || !*name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || find_here(name, &number) == 0) return -1;
    if (make(vol->dir, MODE_DIR | 0755, &n) != 0 || dir_make(&n, vol->dir) != 0) return fail();
    put16(n.raw + I_LINKS, 2);
    node_seal(&n);
    if (entry_add(vol->dir, name, n.number, 2) != 0 || node_open(vol->dir, &parent) != 0) return fail();
    uint32_t links = get16(parent.raw + I_LINKS);
    if (links >= MOST_LINKS) return fail();
    if (links > 1) put16(parent.raw + I_LINKS, links + 1);
    node_seal(&parent);
    return commit();
}

int ext4_rename(const char* from, const char* to) {
    static const uint8_t kinds[16] = { [1] = 5, [2] = 3, [4] = 2, [6] = 4, [8] = 1, [10] = 7, [12] = 6 };       /* as directories have them */
    uint32_t number, other;
    node_t n;
    if (!may_change_here() || find_here(from, &number) != 0) return -1;
    if (strcmp(from, to) == 0) return 0;
    if (find_here(to, &other) == 0 || node_open(number, &n) != 0) return fail();
    touch(&n, 0);
    if (entry_add(vol->dir, to, number, kinds[get16(n.raw + I_MODE) >> 12]) != 0 || entry_remove(vol->dir, from) != 0) return fail();
    return commit();
}

int ext4_get_access(const char* name, fs_access_t* a) {
    uint32_t number;
    inode_t node;
    if (path_find(name, &number, &node) != 0) return -1;
    *a = (fs_access_t){ node.user, node.mode & 0777 };
    return 0;
}

/* The owner may change the mode, and only the system the owner. */
int ext4_set_access(const char* name, const fs_access_t* a) {
    uint32_t number;
    inode_t node;
    node_t n;
    if (!vol->writable || path_find(name, &number, &node) != 0) return -1;
    if (vol->guarded && fs_user() != 0 && (fs_user() != node.user || a->user != node.user)) return -1;
    if (node_open(number, &n) != 0) return fail();
    put16(n.raw + I_MODE, (uint32_t)((node.mode & MODE_KIND) | (a->mode & 0777)));
    if (a->user != node.user) set_owner(n.raw, a->user, a->user);
    touch(&n, 0);
    return commit();
}
