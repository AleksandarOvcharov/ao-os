/* Putting names into directories and taking them out. */
#include "ext4_internal.h"
#include "cp1251.h"

enum { N_INODE = 0, N_LEN = 4, N_NAME_LEN = 6, N_KIND = 7, N_NAME = 8 };
#define TAIL (vol->checksums == CRC32C ? 12u : 0u)      /* a nameless entry at the end of each block has its checksum */

static uint32_t room_for(uint32_t name_len) { return (N_NAME + name_len + 3) & ~3u; }

static uint32_t block_sum(uint32_t seed, const uint8_t* b) { return crc32c(seed, b, vol->block_size - 12); }

static void seal(uint32_t seed, uint8_t* b) {
    if (!TAIL) return;
    uint8_t* tail = b + vol->block_size - 12;
    memset(tail, 0, 12);
    put16(tail + N_LEN, 12);
    tail[N_KIND] = 0xDE;
    put32(tail + N_NAME, block_sum(seed, b));
}

static void put_entry(uint8_t* e, uint32_t number, uint32_t len, const char* name, uint32_t name_len, int kind) {
    put32(e + N_INODE, number);
    put16(e + N_LEN, len);
    e[N_NAME_LEN] = (uint8_t)name_len;
    e[N_KIND] = (uint8_t)kind;
    memcpy(e + N_NAME, name, name_len);
}

/* A directory with an index becomes one without: the block at its root looks like one with two names. */
static int drop_index(node_t* n, uint32_t seed) {
    enum { LEVELS = 30 };
    inode_t dir;
    uint64_t block;
    uint32_t run;
    inode_parse(n->raw, &dir);
    uint8_t* b = inode_map(&dir, 0, &block, &run) == 0 && block ? change(block) : 0;
    if (!b || b[LEVELS]) return -1;             /* shortcut: no new names in folders of tens of thousands of files; when someone needs it */
    memset(b + 24, 0, vol->block_size - 24);
    put16(b + 12 + N_LEN, 12);
    put16(b + 24 + N_LEN, vol->block_size - 24 - TAIL);
    seal(seed, b);
    put32(n->raw + I_FLAGS, get32(n->raw + I_FLAGS) & ~FLAG_INDEX);
    node_seal(n);
    return 0;
}

/* The block at this place in a directory, to be changed. */
static uint8_t* open_block(const node_t* n, uint64_t at) {
    inode_t dir;
    uint64_t block;
    uint32_t run;
    inode_parse(n->raw, &dir);
    uint8_t* b = inode_map(&dir, at / vol->block_size, &block, &run) == 0 && block ? change(block) : 0;
    return b && TAIL && get32(b + vol->block_size - 4) != block_sum(inode_seed(n->number, n->raw), b) ? 0 : b;
}

static void touch(const node_t* n) {
    put32(n->raw + I_MTIME, now());
    put32(n->raw + I_CTIME, now());
    node_seal(n);
}

int entry_add(uint32_t number, const char* name, uint32_t child, int kind) {
    static uint8_t look[MAX_BLOCK];
    char text[3 * FS_MAX_FILENAME];
    node_t n;
    size_t len = strlen(name);
    if (!len || len >= FS_MAX_FILENAME) return -1;
    for (size_t i = 0; i < len; i++) if (!cp1251_is_text((unsigned char)name[i]) || name[i] == '/') return -1;
    uint32_t bs = vol->block_size, bytes = (uint32_t)cp1251_to_utf8(name, (int)len, text), need = room_for(bytes);
    if (bytes > 255 || node_open(number, &n) != 0) return -1;
    uint32_t seed = inode_seed(number, n.raw);
    if (get32(n.raw + I_FLAGS) & FLAG_INDEX && drop_index(&n, seed) != 0) return -1;

    inode_t dir;
    inode_parse(n.raw, &dir);
    for (uint64_t at = 0; at < dir.size; at += bs) {
        if (inode_data(&dir, at, look, bs) != 0) return -1;
        for (uint32_t i = 0, step; i < bs - TAIL; i += step) {
            step = get16(look + i + N_LEN);
            if (step < 8 || step % 4 || step > bs - TAIL - i) return -1;
            uint32_t used = get32(look + i + N_INODE) ? room_for(look[i + N_NAME_LEN]) : 0;
            if (step < used + need) continue;
            uint8_t* b = open_block(&n, at);
            if (!b) return -1;
            if (used) put16(b + i + N_LEN, used);
            put_entry(b + i + used, child, step - used, text, bytes, kind);
            seal(seed, b);
            touch(&n);
            return 0;
        }
    }
    uint32_t got, at = (uint32_t)(dir.size / bs), run;
    uint64_t block, near = 0;
    if (at) inode_map(&dir, at - 1, &near, &run);
    block = blocks_take(near + 1, 1, &got);
    uint8_t* b = block && node_add(&n, at, block, 1) == 0 ? change_new(block) : 0;
    if (!b) return -1;
    put_entry(b, child, bs - TAIL, text, bytes, kind);
    seal(seed, b);
    put32(n.raw + I_SIZE, (uint32_t)dir.size + bs);
    touch(&n);
    return 0;
}

int entry_remove(uint32_t number, const char* name) {
    walk_t w;
    node_t n;
    uint32_t child;
    if (name_find(number, name, strlen(name), &child, &w) != 0 || node_open(number, &n) != 0) return -1;
    uint8_t* b = open_block(&n, w.here);
    if (!b) return -1;
    uint8_t* e = b + w.here % vol->block_size;
    if (w.before) put16(e - w.before + N_LEN, w.before + get16(e + N_LEN));
    else put32(e + N_INODE, 0);
    seal(inode_seed(number, n.raw), b);
    touch(&n);
    return 0;
}

/* A new directory's only block */
void dir_block(uint8_t* b, uint32_t number, uint32_t parent, uint32_t seed) {
    memset(b, 0, vol->block_size);
    put_entry(b, number, 12, ".", 1, 2);
    put_entry(b + 12, parent, vol->block_size - 12 - TAIL, "..", 2, 2);
    seal(seed, b);
}

int dir_make(node_t* n, uint32_t parent) {
    uint32_t got;
    uint64_t block = blocks_take(vol->first_block + (uint64_t)((n->number - 1) / vol->inodes_per_group) * vol->blocks_per_group, 1, &got);
    uint8_t* b = block && node_add(n, 0, block, 1) == 0 ? change_new(block) : 0;
    if (!b) return -1;
    dir_block(b, n->number, parent, inode_seed(n->number, n->raw));
    put32(n->raw + I_SIZE, vol->block_size);
    return 0;
}

int dir_empty(uint32_t number) {
    static uint8_t b[MAX_BLOCK];
    inode_t dir;
    if (inode_read(number, &dir) != 0 || dir.size > 0x7FFFFFFF) return -1;
    for (uint64_t at = 0; at < dir.size; at += vol->block_size) {
        if (inode_data(&dir, at, b, vol->block_size) != 0) return -1;
        for (uint32_t i = 0, step; i < vol->block_size; i += step) {
            step = get16(b + i + N_LEN);
            if (step < 8 || step % 4 || step > vol->block_size - i) return -1;
            const uint8_t* e = b + i;
            if (get32(e + N_INODE) && !(e[N_NAME_LEN] <= 2 && e[N_NAME] == '.' && (e[N_NAME_LEN] == 1 || e[N_NAME + 1] == '.'))) return -1;
        }
    }
    return 0;
}
