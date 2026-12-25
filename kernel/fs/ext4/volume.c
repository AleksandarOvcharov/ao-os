/* The superblock, and the blocks of a volume. */
#include "ext4_internal.h"
#include "block_cache.h"
#include "disk.h"
#include "klog.h"
#include "partition.h"
#include "rtc.h"

#define LINUX 0x83                              /* the type of a partition in an MBR */

/* Flags of what a driver must know to read a volume, */
#define WIDE           0x80u                    /* 64-bit block numbers */
#define UNDERSTOOD     (0x2u | 0x40u | WIDE | 0x100u | 0x200u | 0x400u | 0x2000u | 0x4000u | 0x10000u | 0x20000u)
                       /* filetype, extents, 64bit, mmp, flex_bg, ea_inode, csum_seed, largedir, encrypt, casefold */
#define SEED_STORED    0x2000u
#define WRITABLE       (0x2u | 0x40u | WIDE | 0x200u | SEED_STORED | 0x4000u)
#define MUST_HAVE      (0x2u | 0x40u)           /* filetype and extents: what ext4 has and ext2 and ext3 do not */
/* and to write to it */
#define GROUP_SUMS     0x10u
#define ALL_SUMS       0x400u
#define WRITABLE_RO    (0x1u | 0x2u | 0x4u | 0x8u | GROUP_SUMS | 0x20u | 0x40u | ALL_SUMS | ORPHANS_LISTED)
                       /* sparse_super, large_file, btree_dir, huge_file, gdt_csum, dir_nlink, extra_isize, metadata_csum, orphan_present */
#define HAS_JOURNAL    0x4u
#define TWO_SUPERS     0x200u                   /* sparse_super2 */

typedef struct __attribute__((packed)) {
    uint32_t inodes, blocks, reserved, free_blocks, free_inodes, first_block, block_shift, cluster_shift;
    uint32_t blocks_per_group, clusters_per_group, inodes_per_group, times[2];
    uint16_t mounts, max_mounts, magic, state, errors, minor;
    uint32_t checked, interval, system, revision, owner, first_inode;
    uint16_t inode_size, group;
    uint32_t compat, incompat, ro_compat;
    uint8_t  uuid[16], names[16 + 64 + 4 + 2];
    uint16_t spare_groups_blocks;               /* at 206: room for the table of groups to grow */
    uint8_t  journal_uuid[16];
    uint32_t journal_inode, journal_device, orphan;
    uint8_t  hash[16 + 2];
    uint16_t group_size;                        /* at 254 */
    uint8_t  more[80];
    uint32_t blocks_high, reserved_high, free_blocks_high;      /* at 336 */
    uint8_t  even_more[624 - 348];
    uint32_t seed;                              /* at 624 */
    uint8_t  rest[1024 - 628];
} super_t;
_Static_assert(__builtin_offsetof(super_t, spare_groups_blocks) == 206 && __builtin_offsetof(super_t, orphan) == S_ORPHAN && __builtin_offsetof(super_t, group_size) == 254 &&
               __builtin_offsetof(super_t, blocks_high) == 336 && __builtin_offsetof(super_t, seed) == 624 && sizeof(super_t) == 1024, "ext4 superblock has the wrong shape");

static volume_t volumes[EXT4_VOLUMES];
volume_t* vol = &volumes[0];

static int transfer(uint64_t block, uint32_t offset, uint8_t* in, const uint8_t* out, uint32_t len) {
    if (block >= vol->blocks || offset > vol->block_size || len > vol->block_size - offset) return -1;
    uint64_t sector = vol->start + block * (vol->block_size / SECTOR_SIZE) + offset / SECTOR_SIZE;
    offset %= SECTOR_SIZE;
    for (; len; sector++, offset = 0) {
        uint8_t buffer[SECTOR_SIZE];
        uint32_t n = SECTOR_SIZE - offset < len ? SECTOR_SIZE - offset : len;
        if (sector > 0xFFFFFFFF || ((in || n < SECTOR_SIZE) && block_cache_read_sector((uint32_t)sector, buffer) != 0)) return -1;
        if (in) { memcpy(in, buffer + offset, n); in += n; }
        else {
            memcpy(buffer + offset, out, n);
            if (block_cache_write_sector((uint32_t)sector, buffer) != 0) return -1;
            out += n;
        }
        len -= n;
    }
    return 0;
}

int block_on_disk(uint64_t block, uint32_t offset, void* out, uint32_t len) { return transfer(block, offset, out, 0, len); }
int block_write(uint64_t block, uint32_t offset, const void* data, uint32_t len) { return transfer(block, offset, 0, data, len); }

int block_read(uint64_t block, uint32_t offset, void* out, uint32_t len) {
    const uint8_t* b = changed(block);
    if (!b) return block_on_disk(block, offset, out, len);
    if (offset > vol->block_size || len > vol->block_size - offset) return -1;
    memcpy(out, b + offset, len);
    return 0;
}

int super_read(uint8_t super[1024]) {
    for (uint32_t i = 0; i < 2; i++) if (block_cache_read_sector(vol->start + 2 + i, super + i * SECTOR_SIZE) != 0) return -1;
    return 0;
}

int super_write(uint8_t super[1024]) {
    super_seal(super);
    return block_cache_write_sector(vol->start + 2, super);     /* the second half never changes: see super_seal() */
}

uint32_t now(void) {
    rtc_time_t t;
    rtc_read(&t);
    uint32_t y = t.year - (t.month < 3), m = (t.month + 9u) % 12;       /* years that begin in March, so that the odd day is the last */
    return ((y * 365 + y / 4 - y / 100 + y / 400 + (m * 153 + 2) / 5 + t.day - 1 - 719468) * 24 + t.hour) * 3600 + t.minute * 60u + t.second;
}

static uint32_t is_wide(const super_t* s) { return s->incompat & WIDE; }

/* All that reading needs. */
static int understand(const super_t* s) {
    vol->block_size = s->block_shift <= 2 ? 1024u << s->block_shift : 0;
    vol->inode_size = s->revision ? s->inode_size : 128;
    vol->group_size = is_wide(s) ? s->group_size : 32;
    vol->inodes = s->inodes;
    vol->inodes_per_group = s->inodes_per_group;
    vol->blocks = s->blocks | (is_wide(s) ? (uint64_t)s->blocks_high << 32 : 0);
    vol->groups_at = s->block_shift ? 1 : 2;      /* the block after the superblock */
    /* An inode and a descriptor never lie across two blocks. */
    return vol->block_size && vol->inode_size >= 128 && vol->inode_size <= vol->block_size && !(vol->inode_size & (vol->inode_size - 1)) &&
           vol->group_size >= (is_wide(s) ? 64u : 32u) && vol->group_size <= vol->block_size && !(vol->group_size & (vol->group_size - 1)) && vol->inodes_per_group ? 0 : -1;
}

/* What writing needs besides. -1: AO OS can only read this volume. */
static int prepare(const super_t* s) {
    uint32_t bits = vol->block_size * 8;
    vol->checksums = s->ro_compat & ALL_SUMS ? CRC32C : s->ro_compat & GROUP_SUMS ? CRC16 : NO_CHECKSUMS;
    memcpy(vol->uuid, s->uuid, 16);
    vol->seed = s->incompat & SEED_STORED ? s->seed : crc32c(~0u, s->uuid, 16);
    vol->first_block = s->first_block;
    vol->blocks_per_group = s->blocks_per_group;
    vol->spare_groups_blocks = s->spare_groups_blocks;
    vol->sparse = s->ro_compat & 1;
    if (s->incompat & ~(WRITABLE | NEEDS_RECOVERY) || (s->incompat & MUST_HAVE) != MUST_HAVE || s->ro_compat & ~WRITABLE_RO || !(s->compat & HAS_JOURNAL) ||
        s->compat & TWO_SUPERS || (s->state & 3) != 1 || s->journal_device || s->first_block != (vol->block_size == 1024) || vol->blocks <= s->first_block ||
        !vol->blocks_per_group || vol->blocks_per_group > bits || vol->blocks_per_group % 8 || vol->inodes_per_group > bits || vol->inodes_per_group % 8 ||
        (vol->checksums == CRC32C && crc32c(~0u, s, S_CHECKSUM) != get32((const uint8_t*)s + S_CHECKSUM))) return -1;
    uint64_t groups = (vol->blocks - s->first_block + vol->blocks_per_group - 1) / vol->blocks_per_group;
    vol->groups = (uint32_t)groups;
    return groups * vol->inodes_per_group == vol->inodes ? 0 : -1;
}

int ext4_mount(int volume, uint32_t disk, uint32_t start, int kind) {
    super_t s;
    inode_t root;
    vol = &volumes[volume];
    forget();
    if (kind != PARTITION_NONE && kind != PARTITION_GPT && kind != LINUX) return -1;
    disk_select(disk);
    memset(vol, 0, sizeof *vol);
    vol->disk = disk;
    vol->start = start;
    if (start > 0xFFFFFFFF - 3 || super_read((uint8_t*)&s) != 0 || s.magic != 0xEF53) return -1;
    if (s.incompat & ~(UNDERSTOOD | NEEDS_RECOVERY)) { klog_warn("The ext4 volume has a feature that AO OS does not know"); return -1; }
    if (understand(&s) != 0) goto damaged;
    vol->writable = prepare(&s) == 0;
    if (s.incompat & NEEDS_RECOVERY) {
        if (!vol->writable || journal_recover(s.journal_inode) != 0) { klog_warn("The ext4 volume was not unmounted cleanly: use it in Linux once"); return -1; }
        klog_info("ext4: finished what was interrupted");
        if (super_read((uint8_t*)&s) != 0 || understand(&s) != 0) goto damaged;
        vol->writable = prepare(&s) == 0 && journal_open(s.journal_inode) == 0 && count_free() == 0;
    }
    vol->dir = ROOT_INODE;
    strcpy(vol->cwd, "/");
    if (inode_read(ROOT_INODE, &root) != 0 || (root.mode & MODE_KIND) != MODE_DIR) goto damaged;
    vol->writable = vol->writable && journal_open(s.journal_inode) == 0 && orphan_finish() == 0;
    if (!vol->writable) klog_info("The ext4 volume is mounted for reading only");
    return 0;
damaged:
    klog_warn("The ext4 volume is damaged, or its blocks are larger than 4 KB");
    return -1;
}

void ext4_use(int volume) {
    vol = &volumes[volume];
    disk_select(vol->disk);
}

const char* ext4_name(void) { return vol->writable ? "ext4" : "ext4 (read only)"; }

void ext4_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    super_t s;
    *total_kb = *used_kb = *free_kb = 0;
    if (super_read((uint8_t*)&s) != 0) return;
    *total_kb = (uint32_t)(vol->blocks * (vol->block_size / 1024));
    *free_kb = (uint32_t)((s.free_blocks | (is_wide(&s) ? (uint64_t)s.free_blocks_high << 32 : 0)) * (vol->block_size / 1024));
    *used_kb = *total_kb - *free_kb;
}
