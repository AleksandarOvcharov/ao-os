/* Changing an inode, and the tree of extents that says where its blocks are. AO OS only adds to the end of a file and
 * takes away from it, so only the last branch of the tree ever changes. */
#include "ext4_internal.h"

#define TREE 0xF30A
#define DEEPEST 5
enum { T_MAGIC = 0, T_COUNT = 2, T_MOST = 4, T_DEPTH = 6 };                     /* the first 12 bytes; then 12 for each entry */
enum { E_FIRST = 0, E_LEN = 4, E_HIGH = 6, E_LOW = 8,                           /* a piece of the file */
       B_LOW = 4, B_HIGH = 8 };                                                 /* a block with more of them */
#define LONGEST 32768u

static uint8_t* entry(uint8_t* t, uint32_t i) { return t + 12 * (i + 1); }
static uint32_t count(const uint8_t* t) { return get16(t + T_COUNT); }
static uint64_t piece_at(const uint8_t* e) { return (uint64_t)get16(e + E_HIGH) << 32 | get32(e + E_LOW); }
static uint64_t branch_at(const uint8_t* e) { return (uint64_t)get16(e + B_HIGH) << 32 | get32(e + B_LOW); }
static uint32_t piece_len(const uint8_t* e) { uint32_t n = get16(e + E_LEN); return n > LONGEST ? n - LONGEST : n; }     /* longer: reserved, not written */
static uint32_t most(void) { return (vol->block_size - 12) / 12; }

static void sectors_add(uint8_t* raw, int64_t blocks) {
    uint64_t n = ((uint64_t)get16(raw + I_SECTORS_HIGH) << 32 | get32(raw + I_SECTORS)) + (uint64_t)(blocks * (int64_t)(vol->block_size / SECTOR_SIZE));
    put32(raw + I_SECTORS, (uint32_t)n);
    put16(raw + I_SECTORS_HIGH, (uint32_t)(n >> 32));
}

static uint32_t tree_sum(const node_t* n, const uint8_t* t) { return crc32c(inode_seed(n->number, n->raw), t, 12 + 12 * most()); }
static void tree_seal(const node_t* n, uint8_t* t) { if (vol->checksums == CRC32C && t != n->raw + I_MAP) put32(t + 12 + 12 * most(), tree_sum(n, t)); }

int node_open(uint32_t number, node_t* n) {
    uint64_t block;
    uint32_t at;
    if (!vol->writable || inode_place(number, &block, &at) != 0 || !(n->raw = change(block))) return -1;
    n->raw += at;
    n->number = number;
    uint32_t high = vol->inode_size > 128 && get16(n->raw + I_EXTRA) >= 4 ? get16(n->raw + I_CHECKSUM_HIGH) : 0;
    if (vol->checksums == CRC32C && inode_sum(number, n->raw) != (high << 16 | get16(n->raw + I_CHECKSUM))) return -1;
    return get32(n->raw + I_FLAGS) & (FLAG_IMMUTABLE | FLAG_APPEND | FLAG_ENCRYPTED | FLAG_HUGE | FLAG_VERITY) ? -1 : 0;
}

void node_seal(const node_t* n) {
    if (vol->checksums != CRC32C) return;
    uint32_t c = inode_sum(n->number, n->raw);
    put16(n->raw + I_CHECKSUM, c);
    if (vol->inode_size > 128 && get16(n->raw + I_EXTRA) >= 4) put16(n->raw + I_CHECKSUM_HIGH, c >> 16);
}

/* The last branch, from the inode to the piece at its end. Returns the depth, or -1. */
static int last_branch(const node_t* n, uint8_t* t[DEEPEST + 1]) {
    if (!(get32(n->raw + I_FLAGS) & FLAG_EXTENTS)) return -1;
    t[0] = n->raw + I_MAP;
    int depth = get16(t[0] + T_DEPTH);
    if (depth > DEEPEST) return -1;
    for (int i = 0; ; i++) {
        if (get16(t[i] + T_MAGIC) != TREE || get16(t[i] + T_DEPTH) != depth - i || count(t[i]) > get16(t[i] + T_MOST) || get16(t[i] + T_MOST) != (i ? most() : 4) ||
            (i && vol->checksums == CRC32C && get32(t[i] + 12 + 12 * most()) != tree_sum(n, t[i])) || (!count(t[i]) && depth)) return -1;
        if (i == depth) return depth;
        if (!(t[i + 1] = change(branch_at(entry(t[i], count(t[i]) - 1))))) return -1;
    }
}

int node_add(node_t* n, uint32_t at, uint64_t block, uint32_t len) {
    uint8_t* t[DEEPEST + 1];
    int depth = last_branch(n, t);
    if (depth < 0) return -1;
    uint8_t *leaf = t[depth], *e = count(leaf) ? entry(leaf, count(leaf) - 1) : 0;
    if (e && at < get32(e + E_FIRST) + piece_len(e)) return -1;
    if (e && get16(e + E_LEN) + len <= LONGEST && get32(e + E_FIRST) + get16(e + E_LEN) == at && piece_at(e) + get16(e + E_LEN) == block) {
        put16(e + E_LEN, get16(e + E_LEN) + len);
        tree_seal(n, leaf);
        sectors_add(n->raw, len);
        return 0;
    }
    int level = depth;                          /* the lowest with room */
    while (level >= 0 && count(t[level]) >= get16(t[level] + T_MOST)) level--;
    uint32_t got;
    if (level < 0) {                            /* the tree grows at its root: what is in the inode moves into a block */
        uint64_t b = depth < DEEPEST ? blocks_take(block, 1, &got) : 0;
        uint8_t* down = b ? change_new(b) : 0;
        if (!down) return -1;
        memcpy(down, t[0], 60);
        put16(down + T_MOST, most());
        tree_seal(n, down);
        put16(t[0] + T_COUNT, 1);
        put16(t[0] + T_DEPTH, (uint32_t)depth + 1);
        e = entry(t[0], 0);                     /* its first number stays */
        put32(e + B_LOW, (uint32_t)b);
        put32(e + B_HIGH, (uint32_t)(b >> 32));
        sectors_add(n->raw, 1);
        return node_add(n, at, block, len);
    }
    for (;; level++) {
        e = entry(t[level], count(t[level]));
        put16(t[level] + T_COUNT, count(t[level]) + 1);
        put32(e + E_FIRST, at);
        if (level == depth) break;
        uint64_t b = blocks_take(block, 1, &got);
        uint8_t* down = b ? change_new(b) : 0;
        if (!down) return -1;
        put32(e + B_LOW, (uint32_t)b);
        put32(e + B_HIGH, (uint32_t)(b >> 32));
        tree_seal(n, t[level]);
        sectors_add(n->raw, 1);
        put16(down + T_MAGIC, TREE);
        put16(down + T_MOST, most());
        put16(down + T_DEPTH, (uint32_t)(depth - level - 1));
        t[level + 1] = down;
    }
    put16(e + E_LEN, len);
    put16(e + E_HIGH, (uint32_t)(block >> 32));
    put32(e + E_LOW, (uint32_t)block);
    tree_seal(n, t[depth]);
    sectors_add(n->raw, len);
    return 0;
}

int node_cut(node_t* n) {
    uint8_t* t[DEEPEST + 1];
    int depth = last_branch(n, t);
    if (depth < 0) return -1;
    if (!count(t[depth])) return depth ? -1 : 0;
    const uint8_t* e = entry(t[depth], count(t[depth]) - 1);
    if (blocks_give(piece_at(e), piece_len(e)) != 0) return -1;
    sectors_add(n->raw, -(int64_t)piece_len(e));
    for (int i = depth; ; i--) {
        put16(t[i] + T_COUNT, count(t[i]) - 1);
        tree_seal(n, t[i]);
        if (count(t[i]) || !i) break;
        if (blocks_give(branch_at(entry(t[i - 1], count(t[i - 1]) - 1)), 1) != 0) return -1;
        sectors_add(n->raw, -1);
    }
    if (!count(t[0])) put16(t[0] + T_DEPTH, 0);
    return 1;
}

/* The blocks of a tree have a checksum that depends on whose they are. */
static int new_owner(const node_t* n, uint8_t* t, int depth, int i) {
    if (i && (get16(t + T_MAGIC) != TREE || get16(t + T_DEPTH) != depth - i || count(t) > most() || get16(t + T_MOST) != most())) return -1;
    if (i < depth)
        for (uint32_t k = 0; k < count(t); k++) {
            uint8_t* down = change(branch_at(entry(t, k)));
            if (!down || new_owner(n, down, depth, i + 1) != 0) return -1;
        }
    tree_seal(n, t);
    return 0;
}

int node_swap(node_t* a, node_t* b) {
    static const struct { uint8_t at, len; } parts[] = { { I_SIZE, 4 }, { I_SECTORS, 4 }, { I_MAP, 60 }, { I_SIZE_HIGH, 4 }, { I_SECTORS_HIGH, 2 } };
    uint8_t old[60];
    if (!(get32(a->raw + I_FLAGS) & get32(b->raw + I_FLAGS) & FLAG_EXTENTS)) return -1;
    for (int i = 0; i < 5; i++) {
        memcpy(old, a->raw + parts[i].at, parts[i].len);
        memcpy(a->raw + parts[i].at, b->raw + parts[i].at, parts[i].len);
        memcpy(b->raw + parts[i].at, old, parts[i].len);
    }
    if (vol->checksums != CRC32C) return 0;
    uint32_t da = get16(a->raw + I_MAP + T_DEPTH), db = get16(b->raw + I_MAP + T_DEPTH);
    if (da > DEEPEST || db > DEEPEST || count(a->raw + I_MAP) > 4 || count(b->raw + I_MAP) > 4) return -1;
    return new_owner(a, a->raw + I_MAP, (int)da, 0) == 0 && new_owner(b, b->raw + I_MAP, (int)db, 0) == 0 ? 0 : -1;
}

int node_grow(node_t* n, const uint8_t* data, uint32_t len) {
    static const uint8_t zeros[MAX_BLOCK];
    inode_t now;
    uint64_t block, size;
    uint32_t run, bs = vol->block_size;
    while (len) {
        inode_parse(n->raw, &now);
        size = now.size;
        uint32_t in = (uint32_t)(size % bs), bytes = bs - in < len ? bs - in : len;
        if (in) {                               /* what is left of its last block */
            if (inode_map(&now, size / bs, &block, &run) != 0 || !block || block_write(block, in, data, bytes) != 0 ||
                block_write(block, in + bytes, zeros, bs - in - bytes) != 0) return -1;
        } else {
            uint32_t at = (uint32_t)(size / bs), got = 0;
            uint64_t near = vol->first_block + (uint64_t)((n->number - 1) / vol->inodes_per_group) * vol->blocks_per_group;
            if (at && inode_map(&now, at - 1, &block, &run) == 0 && block) near = block + 1;
            block = blocks_take(near, (len + bs - 1) / bs, &got);
            if (!block || node_add(n, at, block, got) != 0) return -1;
            if ((uint64_t)got * bs < len) len -= bytes = got * bs; else bytes = len, len = 0;
            for (uint32_t i = 0; i < got; i++) {
                uint32_t here = bytes - i * bs < bs ? bytes - i * bs : bs;
                if (block_write(block + i, 0, data + i * bs, here) != 0 || block_write(block + i, here, zeros, bs - here) != 0) return -1;
            }
            len += bytes;
        }
        data += bytes;
        len -= bytes;
        size += bytes;
        put32(n->raw + I_SIZE, (uint32_t)size);
        put32(n->raw + I_SIZE_HIGH, (uint32_t)(size >> 32));
    }
    return 0;
}
