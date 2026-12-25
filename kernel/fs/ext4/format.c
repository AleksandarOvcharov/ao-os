/* An empty ext4 volume, as mke2fs makes it but simpler: every group has its own maps and inodes. Only what must be there
 * is written; the groups say that the rest was never used. */
#include "ext4_internal.h"
#include "disk.h"
#include "journal_format.h"
#include "partition.h"

#define BLOCK       4096u
#define PER_GROUP   (BLOCK * 8)
#define INODE       256u
#define DESCRIPTOR_SIZE 64u
#define JOURNAL     8                           /* the inode of the journal */
#define FIRST_INODE 11                          /* those before are reserved */

static uint32_t table_blocks, inode_blocks, journal_blocks;

static uint32_t first_map(uint32_t group) { return group * PER_GROUP + (group_has_super(group) ? 1 + table_blocks : 0); }
static uint32_t journal_at(void) { return first_map(0) + 2 + inode_blocks; }

/* The descriptors of a group and those after it that share a block. */
static int write_descriptors(uint32_t from, uint8_t* b) {
    static uint8_t map[BLOCK];
    memset(b, 0, BLOCK);
    for (uint32_t group = from; group < from + BLOCK / DESCRIPTOR_SIZE && group < vol->groups; group++) {
        uint8_t* g = b + (group - from) * DESCRIPTOR_SIZE;
        uint32_t at = first_map(group), blocks = group == vol->groups - 1 ? (uint32_t)vol->blocks - group * PER_GROUP : PER_GROUP;
        uint32_t used = at - group * PER_GROUP + 2 + inode_blocks + (group ? 0 : journal_blocks + 1);
        put32(g + G_BLOCK_MAP, at);
        put32(g + G_INODE_MAP, at + 1);
        put32(g + G_INODES, at + 2);
        put16(g + G_FREE_BLOCKS, blocks - used);
        put16(g + G_FREE_INODES, vol->inodes_per_group - (group ? 0 : FIRST_INODE - 1));
        put16(g + G_UNUSED_INODES, get16(g + G_FREE_INODES));
        put16(g + G_DIRS, group == 0);
        put16(g + G_FLAGS, group ? INODES_UNUSED : 0);
        if (group && group < vol->groups - 1) put16(g + G_FLAGS, INODES_UNUSED | BLOCKS_UNUSED);
        else {
            memset(map, 0, BLOCK);
            for (uint32_t i = 0; i < PER_GROUP; i++) if (i < used || i >= blocks) map[i / 8] |= (uint8_t)(1u << i % 8);
            uint32_t sum = crc32c(vol->seed, map, BLOCK);
            put16(g + G_BLOCK_MAP_SUM, sum);
            put16(g + G_BLOCK_MAP_SUM + G_HIGH, sum >> 16);
            if (block_write(at, 0, map, BLOCK) != 0) return -1;
        }
        if (!group) {
            memset(map, 0, BLOCK);
            for (uint32_t i = 0; i < PER_GROUP; i++) if (i < FIRST_INODE - 1 || i >= vol->inodes_per_group) map[i / 8] |= (uint8_t)(1u << i % 8);
            uint32_t sum = crc32c(vol->seed, map, vol->inodes_per_group / 8);
            put16(g + G_INODE_MAP_SUM, sum);
            put16(g + G_INODE_MAP_SUM + G_HIGH, sum >> 16);
            if (block_write(at + 1, 0, map, BLOCK) != 0) return -1;
        }
        put16(g + G_CHECKSUM, group_sum(group, g));
    }
    return 0;
}

static void make_inode(uint8_t* table, uint32_t number, int mode, int links, uint32_t block, uint32_t blocks) {
    uint8_t* raw = table + (number - 1) * INODE;
    put16(raw + I_MODE, (uint32_t)mode);
    put16(raw + I_LINKS, (uint32_t)links);
    put32(raw + I_SIZE, blocks * BLOCK);
    put32(raw + I_SECTORS, blocks * (BLOCK / SECTOR_SIZE));
    put32(raw + I_FLAGS, FLAG_EXTENTS);
    for (int i = I_ATIME; i <= I_MTIME; i += 4) put32(raw + i, now());
    put32(raw + I_MADE, now());
    put16(raw + I_EXTRA, 32);
    put32(raw + I_MAP, 0x1F30A);                /* one piece, */
    put16(raw + I_MAP + 4, 4);
    put16(raw + I_MAP + 16, blocks);
    put32(raw + I_MAP + 20, block);
    uint32_t sum = inode_sum(number, raw);
    put16(raw + I_CHECKSUM, sum);
    put16(raw + I_CHECKSUM_HIGH, sum >> 16);
}

static int format(uint32_t disk, uint32_t start, uint32_t sectors, const uint8_t id[16]) {
    static uint8_t b[BLOCK];
    static super_t s;
    _Static_assert((FIRST_INODE - 1) * INODE <= BLOCK, "the reserved inodes are in one block");
    uint32_t blocks = sectors / (BLOCK / SECTOR_SIZE), groups;
    forget();
    memset(vol, 0, sizeof *vol);
    for (;; blocks = (groups - 1) * PER_GROUP) {        /* a last group with no room for its own maps is left out */
        groups = (blocks + PER_GROUP - 1) / PER_GROUP;
        if (blocks < 4096) return -1;
        table_blocks = (groups * DESCRIPTOR_SIZE + BLOCK - 1) / BLOCK;
        vol->inodes_per_group = blocks / groups / 4 & ~127u;            /* one for 16 KB */
        inode_blocks = vol->inodes_per_group * INODE / BLOCK;
        if (blocks - (groups - 1) * PER_GROUP >= 1 + table_blocks + 2 + inode_blocks + 64) break;
    }
    journal_blocks = blocks < PER_GROUP ? 1024 : blocks < 8 * PER_GROUP ? 4096 : 8192;
    vol->disk = disk;
    vol->start = start;
    vol->block_size = BLOCK;
    vol->inode_size = INODE;
    vol->group_size = DESCRIPTOR_SIZE;
    vol->blocks = blocks;
    vol->groups = groups;
    vol->blocks_per_group = PER_GROUP;
    vol->sparse = 1;
    vol->checksums = CRC32C;
    vol->seed = crc32c(~0u, id, 16);
    disk_select(disk);

    memset(&s, 0, sizeof s);
    s.inodes = groups * vol->inodes_per_group;
    s.blocks = blocks;
    s.free_inodes = s.inodes - (FIRST_INODE - 1);
    s.block_shift = s.cluster_shift = 2;
    s.blocks_per_group = s.clusters_per_group = PER_GROUP;
    s.inodes_per_group = vol->inodes_per_group;
    s.max_mounts = 0xFFFF;
    s.magic = 0xEF53;
    s.state = s.errors = 1;                     /* clean; go on after an error */
    s.revision = 1;
    s.checked = now();
    s.first_inode = FIRST_INODE;
    s.inode_size = INODE;
    s.compat = HAS_JOURNAL;
    s.incompat = 0x2 | 0x40 | WIDE;             /* filetype, extents */
    s.ro_compat = 0x1 | 0x2 | 0x8 | 0x20 | 0x40 | ALL_SUMS;    /* sparse_super, large_file, huge_file, dir_nlink, extra_isize */
    memcpy(s.uuid, id, 16);
    memcpy(s.names, "AO OS", 5);
    s.journal_inode = JOURNAL;
    s.group_size = DESCRIPTOR_SIZE;
    put32((uint8_t*)&s + 264, now());           /* made */
    put16((uint8_t*)&s + 348, 32);              /* what inodes have besides the first 128 bytes */
    put16((uint8_t*)&s + 350, 32);
    ((uint8_t*)&s)[373] = 1;                    /* the checksums are CRC32C */
    uint64_t left = 0;

    for (uint32_t group = 0; group < groups; group += BLOCK / DESCRIPTOR_SIZE) {
        if (write_descriptors(group, b) != 0) return -1;
        for (uint32_t i = 0; i < BLOCK; i += DESCRIPTOR_SIZE) left += get16(b + i + G_FREE_BLOCKS);
        for (uint32_t copy = 0; copy < groups; copy++)
            if (group_has_super(copy) && block_write(copy * PER_GROUP + 1 + group / (BLOCK / DESCRIPTOR_SIZE), 0, b, BLOCK) != 0) return -1;
    }
    s.free_blocks = (uint32_t)left;

    memset(b, 0, BLOCK);
    make_inode(b, ROOT_INODE, MODE_DIR | 0755, 2, journal_at() + journal_blocks, 1);
    make_inode(b, JOURNAL, MODE_FILE | 0600, 1, journal_at(), journal_blocks);
    if (block_write(first_map(0) + 2, 0, b, BLOCK) != 0) return -1;
    dir_block(b, ROOT_INODE, ROOT_INODE, crc32c(crc32c(vol->seed, &(uint32_t){ ROOT_INODE }, 4), &(uint32_t){ 0 }, 4));
    if (block_write(journal_at() + journal_blocks, 0, b, BLOCK) != 0) return -1;

    memset(b, 0, BLOCK);
    put_big32(b, MAGIC);
    put_big32(b + J_KIND, SUPER);
    put_big32(b + J_BLOCK_SIZE, BLOCK);
    put_big32(b + J_LENGTH, journal_blocks);
    put_big32(b + J_FIRST, 1);
    put_big32(b + J_NEXT, get32(id) >> 1 | 1);  /* what an earlier journal left in these blocks has other numbers, and need not be erased */
    memcpy(b + J_UUID, id, 16);
    put_big32(b + 64, 1);                       /* one file system uses it */
    if (block_write(journal_at(), 0, b, BLOCK) != 0) return -1;

    for (uint32_t i = groups; i-- > 0; ) {      /* the first one last: without it there is no volume */
        if (!group_has_super(i)) continue;
        s.group = (uint16_t)i;
        put32((uint8_t*)&s + S_CHECKSUM, crc32c(~0u, &s, S_CHECKSUM));
        memset(b, 0, BLOCK);
        memcpy(b + (i ? 0 : 1024), &s, sizeof s);
        if (block_write((uint64_t)i * PER_GROUP, 0, b, BLOCK) != 0) return -1;
    }
    return disk_flush() == 0 && ext4_mount(0, disk, start, PARTITION_NONE) == 0 && vol->writable ? ext4_mkdir("lost+found") : -1;
}

/* With the place of volume 0, which may be the one that AO OS runs from: it gets it back. */
int ext4_format(uint32_t disk, uint32_t start, uint32_t sectors, const uint8_t id[16]) {
    static volume_t running;
    ext4_use(0);
    running = *vol;
    int r = format(disk, start, sectors, id);
    *vol = running;
    return r;
}
