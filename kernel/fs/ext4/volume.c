/* The superblock, and the blocks of a volume. */
#include "ext4_internal.h"
#include "block_cache.h"
#include "disk.h"
#include "klog.h"
#include "partition.h"

#define LINUX 0x83                              /* the type of a partition in an MBR */

/* Flags of what a driver must know to read a volume. Those that only matter for writing are not looked at. */
#define NEEDS_RECOVERY 0x4u
#define WIDE           0x80u                    /* 64-bit block numbers */
#define UNDERSTOOD     (0x2u | 0x40u | WIDE | 0x100u | 0x200u | 0x400u | 0x2000u | 0x4000u | 0x10000u | 0x20000u)
                       /* filetype, extents, 64bit, mmp, flex_bg, ea_inode, csum_seed, largedir, encrypt, casefold */

typedef struct __attribute__((packed)) {
    uint32_t inodes, blocks, reserved, free_blocks, free_inodes, first_block, block_shift, cluster_shift;
    uint32_t blocks_per_group, clusters_per_group, inodes_per_group, times[2];
    uint16_t mounts, max_mounts, magic, state, errors, minor;
    uint32_t checked, interval, system, revision, owner, first_inode;
    uint16_t inode_size, group;
    uint32_t compat, incompat, ro_compat;
    uint8_t  names[150];
    uint16_t group_size;                        /* at 254 */
    uint8_t  more[80];
    uint32_t blocks_high, reserved_high, free_blocks_high;      /* at 336 */
} super_t;
_Static_assert(__builtin_offsetof(super_t, group_size) == 254 && __builtin_offsetof(super_t, blocks_high) == 336, "ext4 superblock has the wrong shape");

static volume_t volumes[EXT4_VOLUMES];
volume_t* vol = &volumes[0];

int block_read(uint64_t block, uint32_t offset, void* out, uint32_t len) {
    if (block >= vol->blocks || offset > vol->block_size || len > vol->block_size - offset) return -1;
    uint64_t sector = vol->start + block * (vol->block_size / SECTOR_SIZE) + offset / SECTOR_SIZE;
    offset %= SECTOR_SIZE;
    for (uint8_t* to = out; len; sector++, offset = 0) {
        uint8_t buffer[SECTOR_SIZE];
        uint32_t n = SECTOR_SIZE - offset < len ? SECTOR_SIZE - offset : len;
        if (sector > 0xFFFFFFFF || block_cache_read_sector((uint32_t)sector, buffer) != 0) return -1;
        memcpy(to, buffer + offset, n);
        to += n;
        len -= n;
    }
    return 0;
}

int ext4_mount(int volume, uint32_t disk, uint32_t start, int kind) {
    vol = &volumes[volume];
    uint8_t sector[SECTOR_SIZE];
    super_t s;
    if (kind != PARTITION_NONE && kind != PARTITION_GPT && kind != LINUX) return -1;
    disk_select(disk);
    if (start > 0xFFFFFFFF - 2 || block_cache_read_sector(start + 2, sector) != 0) return -1;
    memcpy(&s, sector, sizeof s);
    if (s.magic != 0xEF53) return -1;
    if (s.incompat & NEEDS_RECOVERY) { klog_warn("The ext4 volume was not unmounted cleanly: use it in Linux once"); return -1; }
    if (s.incompat & ~UNDERSTOOD) { klog_warn("The ext4 volume has a feature that AO OS does not know"); return -1; }

    int wide = (s.incompat & WIDE) != 0;
    memset(vol, 0, sizeof *vol);
    vol->disk = disk;
    vol->start = start;
    vol->block_size = s.block_shift <= 2 ? 1024u << s.block_shift : 0;
    vol->inode_size = s.revision ? s.inode_size : 128;
    vol->group_size = wide ? s.group_size : 32;
    vol->inodes = s.inodes;
    vol->inodes_per_group = s.inodes_per_group;
    vol->blocks = s.blocks | (wide ? (uint64_t)s.blocks_high << 32 : 0);
    vol->free_blocks = s.free_blocks | (wide ? (uint64_t)s.free_blocks_high << 32 : 0);
    vol->groups_at = s.block_shift ? 1 : 2;       /* the block after the superblock */
    vol->dir = ROOT_INODE;
    strcpy(vol->cwd, "/");
    inode_t root;
    /* An inode and a descriptor never lie across two blocks. */
    if (vol->block_size && vol->inode_size >= 128 && vol->inode_size <= vol->block_size && !(vol->inode_size & (vol->inode_size - 1)) &&
        vol->group_size >= (wide ? 64u : 32u) && vol->group_size <= vol->block_size && !(vol->group_size & (vol->group_size - 1)) && vol->inodes_per_group &&
        inode_read(ROOT_INODE, &root) == 0 && (root.mode & MODE_KIND) == MODE_DIR) return 0;
    klog_warn("The ext4 volume is damaged, or its blocks are larger than 4 KB");
    return -1;
}

void ext4_use(int volume) {
    vol = &volumes[volume];
    disk_select(vol->disk);
}

void ext4_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    *total_kb = (uint32_t)(vol->blocks * (vol->block_size / 1024));
    *free_kb = (uint32_t)(vol->free_blocks * (vol->block_size / 1024));
    *used_kb = *total_kb - *free_kb;
}
