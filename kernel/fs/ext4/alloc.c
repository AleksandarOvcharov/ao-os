/* Which blocks and inodes are free. Each group has a map of both, a bit for each. */
#include "ext4_internal.h"

enum { INODES_UNUSED = 1, BLOCKS_UNUSED = 2 };  /* G_FLAGS: that map was never written */

uint8_t* super_change(void) {
    uint8_t* b = change(vol->block_size == 1024);
    return b ? b + (vol->block_size == 1024 ? 0 : 1024) : 0;
}

static void super_add(int64_t blocks, int inodes) {     /* after a super_change() that worked */
    uint8_t* s = super_change();
    uint64_t n = (get32(s + S_FREE_BLOCKS) | (vol->group_size >= 64 ? (uint64_t)get32(s + S_FREE_BLOCKS_HIGH) << 32 : 0)) + (uint64_t)blocks;
    put32(s + S_FREE_BLOCKS, (uint32_t)n);
    if (vol->group_size >= 64) put32(s + S_FREE_BLOCKS_HIGH, (uint32_t)(n >> 32));
    put32(s + S_FREE_INODES, get32(s + S_FREE_INODES) + (uint32_t)inodes);
}

/* Its numbers of 16 and 32 bits have their upper halves in the second part. */
static uint32_t count_of(const uint8_t* g, int field) { return get16(g + field) | (vol->group_size >= 64 ? (uint32_t)get16(g + field + G_HIGH) << 16 : 0); }
static void set_count(uint8_t* g, int field, uint32_t n) {
    put16(g + field, n);
    if (vol->group_size >= 64) put16(g + field + G_HIGH, n >> 16);
}
static uint64_t block_of(const uint8_t* g, int field) { return get32(g + field) | (vol->group_size >= 64 ? (uint64_t)get32(g + field + G_HIGH) << 32 : 0); }

static int group_read(uint32_t group, uint8_t g[64]) {
    uint32_t per = vol->block_size / vol->group_size;
    return block_read(vol->groups_at + group / per, group % per * vol->group_size, g, vol->group_size < 64 ? vol->group_size : 64);
}

static uint8_t* group_change(uint32_t group) {
    uint32_t per = vol->block_size / vol->group_size;
    uint8_t* b = change(vol->groups_at + group / per);
    if (!b) return 0;
    b += group % per * vol->group_size;
    return vol->checksums && get16(b + G_CHECKSUM) != group_sum(group, b) ? 0 : b;
}

/* After each change to a group or one of its maps. */
static void group_seal(uint32_t group, uint8_t* g, const uint8_t* map, int field) {
    if (vol->checksums == CRC32C) set_count(g, field, crc32c(vol->seed, map, (field == G_BLOCK_MAP_SUM ? vol->blocks_per_group : vol->inodes_per_group) / 8));
    if (vol->checksums) put16(g + G_CHECKSUM, group_sum(group, g));
}

static uint64_t group_start(uint32_t group) { return vol->first_block + (uint64_t)group * vol->blocks_per_group; }
static uint32_t group_blocks(uint32_t group) {
    uint64_t left = vol->blocks - group_start(group);
    return left < vol->blocks_per_group ? (uint32_t)left : vol->blocks_per_group;
}

static int bit(const uint8_t* map, uint32_t i) { return map[i / 8] >> i % 8 & 1; }
static void set_bits(uint8_t* map, uint32_t from, uint32_t to) { for (; from < to; from++) map[from / 8] |= (uint8_t)(1u << from % 8); }

static int power_of(uint32_t n, uint32_t base) { while (n % base == 0) n /= base; return n == 1; }
static int has_super(uint32_t group) { return !vol->sparse || group < 2 || power_of(group, 3) || power_of(group, 5) || power_of(group, 7); }

/* The map of a group's blocks or inodes, made if it was never written. */
static uint8_t* map_change(uint32_t group, uint8_t* g, int field) {
    int inodes = field == G_INODE_MAP, unused = vol->checksums ? get16(g + G_FLAGS) & (inodes ? INODES_UNUSED : BLOCKS_UNUSED) : 0;
    uint32_t size = vol->block_size * 8, n = inodes ? vol->inodes_per_group : group_blocks(group), used = 0;
    int sum = inodes ? G_INODE_MAP_SUM : G_BLOCK_MAP_SUM;
    if (!unused) {
        uint8_t* map = change(block_of(g, field));
        if (!map || vol->checksums != CRC32C) return map;
        uint32_t want = crc32c(vol->seed, map, (inodes ? vol->inodes_per_group : vol->blocks_per_group) / 8);
        return count_of(g, sum) == (vol->group_size >= 64 ? want : want & 0xFFFF) ? map : 0;
    }
    uint8_t* map = block_of(g, field) < vol->blocks ? change_new(block_of(g, field)) : 0;
    if (!map) return 0;
    if (!inodes) {
        uint32_t per = vol->block_size / vol->group_size;
        uint64_t start = group_start(group), at[3] = { block_of(g, G_BLOCK_MAP), block_of(g, G_INODE_MAP), block_of(g, G_INODES) };
        if (has_super(group)) set_bits(map, 0, 1 + (vol->groups + per - 1) / per + vol->spare_groups_blocks < n ? 1 + (vol->groups + per - 1) / per + vol->spare_groups_blocks : n);
        for (int i = 0; i < 3; i++)             /* they may be in another group */
            for (uint64_t b = at[i]; b < at[i] + (i == 2 ? vol->inodes_per_group * vol->inode_size / vol->block_size : 1); b++)
                if (b >= start && b - start < n) set_bits(map, (uint32_t)(b - start), (uint32_t)(b - start) + 1);
    }
    for (uint32_t i = 0; i < n; i++) used += (uint32_t)bit(map, i);
    if (n - used != count_of(g, inodes ? G_FREE_INODES : G_FREE_BLOCKS)) return 0;     /* something is there that we do not know of */
    set_bits(map, n, size);
    put16(g + G_FLAGS, get16(g + G_FLAGS) & ~(uint32_t)unused);
    return map;
}

uint64_t blocks_take(uint64_t near, uint32_t want, uint32_t* got) {
    uint32_t first = near >= vol->first_block && near < vol->blocks ? (uint32_t)((near - vol->first_block) / vol->blocks_per_group) : 0;
    for (uint32_t i = 0; i < vol->groups; i++) {
        uint32_t group = (first + i) % vol->groups, n = group_blocks(group), from = i ? 0 : (uint32_t)(near < vol->first_block ? 0 : near - group_start(group));
        uint8_t look[64];
        if (group_read(group, look) != 0) return 0;
        if (!count_of(look, G_FREE_BLOCKS)) continue;
        uint8_t *super = super_change(), *g = group_change(group), *map = g ? map_change(group, g, G_BLOCK_MAP) : 0;
        if (!map || !super) return 0;
        uint32_t at = from;
        while (at < n && bit(map, at)) at++;
        if (at >= n) for (at = 0; at < n && bit(map, at); ) at++;
        if (at >= n) return 0;                  /* the group says that there is one */
        for (*got = 0; *got < want && at + *got < n && !bit(map, at + *got); ) ++*got;
        if (*got > count_of(g, G_FREE_BLOCKS)) return 0;
        set_bits(map, at, at + *got);
        set_count(g, G_FREE_BLOCKS, count_of(g, G_FREE_BLOCKS) - *got);
        group_seal(group, g, map, G_BLOCK_MAP_SUM);
        super_add(-(int64_t)*got, 0);
        return group_start(group) + at;
    }
    return 0;
}

int blocks_give(uint64_t block, uint32_t count) {
    if (block < vol->first_block || block >= vol->blocks || count > vol->blocks - block || !super_change()) return -1;
    while (count) {
        uint32_t group = (uint32_t)((block - vol->first_block) / vol->blocks_per_group), at = (uint32_t)(block - group_start(group)), n = group_blocks(group) - at;
        uint8_t *g = group_change(group), *map = g ? map_change(group, g, G_BLOCK_MAP) : 0;
        if (!map) return -1;
        if (n > count) n = count;
        for (uint32_t i = at; i < at + n; i++) {
            if (!bit(map, i)) return -1;        /* two owners, or damage */
            map[i / 8] &= (uint8_t)~(1u << i % 8);
        }
        set_count(g, G_FREE_BLOCKS, count_of(g, G_FREE_BLOCKS) + n);
        group_seal(group, g, map, G_BLOCK_MAP_SUM);
        super_add(n, 0);
        block += n;
        count -= n;
    }
    return 0;
}

uint32_t inode_take(uint32_t near, int dir) {
    uint32_t first = (near - 1) / vol->inodes_per_group, per = vol->inodes_per_group;
    for (uint32_t i = 0; i < vol->groups; i++) {
        uint32_t group = (first + i) % vol->groups, at = 0;
        uint8_t look[64];
        if (group_read(group, look) != 0) return 0;
        if (!count_of(look, G_FREE_INODES)) continue;
        uint8_t *super = super_change(), *g = group_change(group), *map = g ? map_change(group, g, G_INODE_MAP) : 0;
        if (!map || !super) return 0;
        while (at < per && bit(map, at)) at++;
        if (at >= per) return 0;
        set_bits(map, at, at + 1);
        set_count(g, G_FREE_INODES, count_of(g, G_FREE_INODES) - 1);
        if (dir) set_count(g, G_DIRS, count_of(g, G_DIRS) + 1);
        if (vol->checksums && get16(g + G_UNUSED_INODES) > per - 1 - at) put16(g + G_UNUSED_INODES, per - 1 - at);        /* those after it were never used */
        group_seal(group, g, map, G_INODE_MAP_SUM);
        super_add(0, -1);
        return group * per + at + 1;
    }
    return 0;
}

int inode_give(uint32_t number, int dir) {
    uint32_t group = (number - 1) / vol->inodes_per_group, at = (number - 1) % vol->inodes_per_group;
    uint8_t *super = super_change(), *g = group_change(group), *map = g ? map_change(group, g, G_INODE_MAP) : 0;
    if (!super || !map || !bit(map, at)) return -1;
    map[at / 8] &= (uint8_t)~(1u << at % 8);
    set_count(g, G_FREE_INODES, count_of(g, G_FREE_INODES) + 1);
    if (dir) set_count(g, G_DIRS, count_of(g, G_DIRS) - 1);
    group_seal(group, g, map, G_INODE_MAP_SUM);
    super_add(0, 1);
    return 0;
}

int count_free(void) {
    uint64_t blocks = 0;
    uint32_t inodes = 0;
    for (uint32_t i = 0; i < vol->groups; i++) {
        uint8_t g[64];
        if (group_read(i, g) != 0) return -1;
        blocks += count_of(g, G_FREE_BLOCKS);
        inodes += count_of(g, G_FREE_INODES);
    }
    uint8_t* s = super_change();
    if (!s) return -1;
    put32(s + S_FREE_BLOCKS, 0);
    if (vol->group_size >= 64) put32(s + S_FREE_BLOCKS_HIGH, 0);
    put32(s + S_FREE_INODES, 0);
    super_add((int64_t)blocks, (int)inodes);
    return commit();
}
