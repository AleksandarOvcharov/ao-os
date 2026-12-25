/* Inodes, and which blocks hold what they are about. */
#include "ext4_internal.h"

int inode_read(uint32_t number, inode_t* node) {
    uint8_t raw[128];
    uint32_t low, high = 0;
    if (!number || number > vol->inodes) return -1;
    uint32_t group = (number - 1) / vol->inodes_per_group, index = (number - 1) % vol->inodes_per_group, per = vol->block_size / vol->group_size;
    uint64_t block = vol->groups_at + group / per;
    uint32_t at = group % per * vol->group_size;
    if (block_read(block, at + 8, &low, 4) != 0 || (vol->group_size >= 64 && block_read(block, at + 40, &high, 4) != 0)) return -1;
    per = vol->block_size / vol->inode_size;
    if (block_read(((uint64_t)high << 32 | low) + index / per, index % per * vol->inode_size, raw, sizeof raw) != 0) return -1;
    memcpy(&node->mode, raw, 2);
    memcpy(&low, raw + 4, 4);
    memcpy(&high, raw + 108, 4);
    memcpy(&node->flags, raw + 32, 4);
    memcpy(node->map, raw + 40, sizeof node->map);
    node->size = (uint64_t)high << 32 | low;
    return node->flags & FLAG_ENCRYPTED ? -1 : 0;
}

typedef struct { uint16_t magic, count, max, depth; uint32_t version; } extents_t;
typedef struct { uint32_t first; uint16_t len, high; uint32_t low; } extent_t;          /* a piece of the file */
typedef struct { uint32_t first, low; uint16_t high, unused; } branch_t;                /* a block with more of them */
_Static_assert(sizeof(extents_t) == 12 && sizeof(extent_t) == 12 && sizeof(branch_t) == 12, "ext4 extents have the wrong size");

#define UNWRITTEN 32768u                        /* longer than this: that much more, and it reads as zeros */

/* The 12 bytes at a place in the tree: its root is in the inode, the rest in blocks. */
static int tree_read(const inode_t* node, uint64_t block, uint32_t at, void* out) {
    if (block) return block_read(block, at * 12, out, 12);
    memcpy(out, node->map + at * 12, 12);
    return 0;
}

/* Both kinds of map: *block is where the file's block number n is, or 0 for a hole, and *run how many follow it there. */
static int find_extent(const inode_t* node, uint32_t n, uint64_t* block, uint32_t* run) {
    uint64_t here = 0;
    extents_t head;
    *block = 0;
    *run = 1;
    if (tree_read(node, 0, 0, &head) != 0) return -1;
    for (int depth = head.depth; ; depth--) {
        if (head.magic != 0xF30A || head.depth != depth || depth > 5 || (head.count + 1u) * 12 > (here ? vol->block_size : sizeof node->map)) return -1;
        uint32_t low = 0, high = head.count;    /* the last entry that begins at n or before */
        while (low < high) {
            uint32_t middle = (low + high) / 2, first[3];
            if (tree_read(node, here, middle + 1, first) != 0) return -1;
            if (first[0] <= n) low = middle + 1; else high = middle;
        }
        if (!low) return 0;
        if (!depth) {
            extent_t e;
            if (tree_read(node, here, low, &e) != 0) return -1;
            uint32_t len = e.len > UNWRITTEN ? e.len - UNWRITTEN : e.len;
            if (n - e.first >= len) return 0;
            *run = len - (n - e.first);
            if (e.len <= UNWRITTEN) *block = ((uint64_t)e.high << 32 | e.low) + (n - e.first);
            return e.len <= UNWRITTEN && !*block ? -1 : 0;
        }
        branch_t b;
        if (tree_read(node, here, low, &b) != 0) return -1;
        here = (uint64_t)b.high << 32 | b.low;
        if (!here || tree_read(node, here, 0, &head) != 0) return -1;
    }
}

/* ext2 and ext3: twelve block numbers, then a block of them, a block of such blocks, and one more level. */
static int find_listed(const inode_t* node, uint64_t n, uint64_t* block, uint32_t* run) {
    uint32_t per = vol->block_size / 4, at, level = 0;
    uint64_t covers = 1;
    *run = 1;
    if (n >= 12) {
        n -= 12;
        for (level = 1, covers = per; n >= covers; level++, covers *= per) {
            if (level == 3) return -1;
            n -= covers;
        }
    }
    memcpy(&at, node->map + 4 * (level ? 11 + level : n), 4);
    for (; level && at; level--) {
        covers /= per;
        if (block_read(at, (uint32_t)(n / covers) * 4, &at, 4) != 0) return -1;
        n %= covers;
    }
    *block = at;
    return 0;
}

int inode_data(const inode_t* node, uint64_t offset, void* out, uint32_t len) {
    uint8_t* to = out;
    while (len) {
        uint64_t n = offset / vol->block_size, block;
        uint32_t in = (uint32_t)(offset % vol->block_size), run;
        if (n > 0xFFFFFFFF || (node->flags & FLAG_EXTENTS ? find_extent(node, (uint32_t)n, &block, &run) : find_listed(node, n, &block, &run)) != 0) return -1;
        for (; run && len; run--, in = 0) {
            uint32_t bytes = vol->block_size - in < len ? vol->block_size - in : len;
            if (!block) memset(to, 0, bytes);
            else if (block_read(block++, in, to, bytes) != 0) return -1;
            to += bytes;
            offset += bytes;
            len -= bytes;
        }
    }
    return 0;
}
