#ifndef EXT4_INTERNAL_H
#define EXT4_INTERNAL_H

/* Private to kernel/fs/ext4/. Everything returns 0 or -1 if nothing else is said. */

#include "ext4.h"
#include "string.h"

#define SECTOR_SIZE 512
#define MAX_BLOCK   4096
#define ROOT_INODE  2

typedef struct {
    uint16_t mode;
    uint32_t user, group;
    uint32_t flags;
    uint64_t size;
    uint8_t map[60];                /* where its blocks are, or the text of a short link */
} inode_t;

typedef struct {
    uint32_t disk, start;           /* where the volume is */
    uint32_t block_size, inode_size, group_size;    /* bytes: of a block, an inode, a group's descriptor */
    uint32_t inodes, inodes_per_group;
    uint64_t blocks, groups_at;     /* groups_at: the block where the descriptors begin */
    uint32_t dir;                   /* the current directory's inode */
    char cwd[FS_MAX_FILENAME];
    int guarded;                    /* files have owners. Not on USB: there the numbers are those of another computer */
    /* For writing only */
    int writable;                   /* 0 also after an error: what is on the disk is then not known */
    int checksums;                  /* CRC16: of the groups; CRC32C: of everything */
    uint32_t seed;                  /* all CRC32Cs start from it */
    uint8_t uuid[16];
    uint32_t first_block, blocks_per_group, groups, spare_groups_blocks, sparse;
    inode_t journal;
} volume_t;

extern volume_t* vol;

enum { NO_CHECKSUMS, CRC16, CRC32C };

#define MODE_KIND 0xF000
#define MODE_DIR  0x4000
#define MODE_FILE 0x8000
#define MODE_LINK 0xA000

#define FLAG_IMMUTABLE 0x10u
#define FLAG_APPEND    0x20u
#define FLAG_ENCRYPTED 0x800u
#define FLAG_INDEX     0x1000u
#define FLAG_HUGE      0x40000u     /* its blocks are not counted in sectors */
#define FLAG_EXTENTS   0x80000u
#define FLAG_VERITY    0x100000u

/* Where things are in an inode on the disk */
enum { I_MODE = 0, I_UID = 2, I_SIZE = 4, I_ATIME = 8, I_CTIME = 12, I_MTIME = 16, I_DTIME = 20, I_GID = 24, I_LINKS = 26, I_SECTORS = 28, I_FLAGS = 32,
       I_MAP = 40, I_GENERATION = 100, I_ATTRIBUTES = 104, I_SIZE_HIGH = 108, I_SECTORS_HIGH = 116, I_ATTRIBUTES_HIGH = 118, I_UID_HIGH = 120, I_GID_HIGH = 122, I_CHECKSUM = 124,
       I_EXTRA = 128, I_CHECKSUM_HIGH = 130, I_CTIME_EXTRA = 132, I_MADE = 144 };
/* in a group's descriptor; the upper halves are 32 bytes further on */
enum { G_BLOCK_MAP = 0, G_INODE_MAP = 4, G_INODES = 8, G_FREE_BLOCKS = 12, G_FREE_INODES = 14, G_DIRS = 16, G_FLAGS = 18, G_BLOCK_MAP_SUM = 24,
       G_INODE_MAP_SUM = 26, G_UNUSED_INODES = 28, G_CHECKSUM = 30, G_HIGH = 32 };
enum { INODES_UNUSED = 1, BLOCKS_UNUSED = 2 };      /* G_FLAGS: that map was never written */
/* and in the superblock */
enum { S_FREE_BLOCKS = 12, S_FREE_INODES = 16, S_WRITTEN = 48, S_INCOMPAT = 96, S_RO_COMPAT = 100, S_LAST_MOUNTED = 136, S_ORPHAN = 232, S_FREE_BLOCKS_HIGH = 344, S_ORPHAN_FILE = 640, S_CHECKSUM = 1020 };

#define NEEDS_RECOVERY 0x4u         /* in S_INCOMPAT */
#define ORPHANS_LISTED 0x10000u     /* in S_RO_COMPAT: Linux may have some in the file for them */

/* more of these flags */
#define HAS_JOURNAL    0x4u         /* S_COMPAT */
#define WIDE           0x80u        /* S_INCOMPAT: 64-bit block numbers */
#define GROUP_SUMS     0x10u        /* S_RO_COMPAT */
#define ALL_SUMS       0x400u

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

static inline uint16_t get16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }
static inline uint32_t get32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void put16(uint8_t* p, uint32_t v) { uint16_t s = (uint16_t)v; memcpy(p, &s, 2); }
static inline void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
static inline uint32_t big32(const uint8_t* p) { return __builtin_bswap32(get32(p)); }
static inline void put_big32(uint8_t* p, uint32_t v) { put32(p, __builtin_bswap32(v)); }

/* volume.c */
int block_read(uint64_t block, uint32_t offset, void* out, uint32_t len);       /* inside one block; sees the changes not yet written */
int block_on_disk(uint64_t block, uint32_t offset, void* out, uint32_t len);    /* does not */
int block_write(uint64_t block, uint32_t offset, const void* data, uint32_t len);       /* at once */
int super_read(uint8_t super[1024]);            /* from the disk */
int super_write(uint8_t super[1024]);
uint32_t now(void);

/* inode.c */
int inode_place(uint32_t number, uint64_t* block, uint32_t* at);
void inode_parse(const uint8_t* raw, inode_t* node);
int inode_read(uint32_t number, inode_t* node);
enum { MAY_ENTER = 1, MAY_WRITE = 2, MAY_READ = 4 };
int inode_may(const inode_t* node, int what);   /* 1 if the user who asks may do all of it */
int inode_map(const inode_t* node, uint64_t n, uint64_t* block, uint32_t* run);     /* where block n of it is, or 0 for a hole, and how many follow it there */
int inode_data(const inode_t* node, uint64_t offset, void* out, uint32_t len);  /* all of it is before the end of the file */

/* dir.c */
typedef struct {
    inode_t node;
    uint64_t at;                    /* the next name */
    uint64_t here;                  /* the one that was found */
    uint32_t before;                /* that much before it is another in the same block; 0: it is the first */
} walk_t;
int path_find(const char* path, uint32_t* number, inode_t* node);               /* follows links */
int name_find(uint32_t dir, const char* name, size_t len, uint32_t* number, walk_t* w);

/* checksum.c */
uint32_t crc32c(uint32_t crc, const void* data, uint32_t len);
void super_seal(uint8_t super[1024]);
uint16_t group_sum(uint32_t group, const uint8_t* g);
uint32_t inode_seed(uint32_t number, const uint8_t* raw);
uint32_t inode_sum(uint32_t number, const uint8_t* raw);

/* journal.c. A change to the file system is made in memory, block by block, and then written as one: after a power cut
 * either all of it is there or nothing. */
uint8_t* change(uint64_t block);                /* the block, to be changed. 0: not readable, or the change is too large */
uint8_t* change_new(uint64_t block);            /* the same for one that had nothing in it: all zeros */
const uint8_t* changed(uint64_t block);         /* 0 if it is not part of the change */
int change_large(void);                         /* time to commit() */
int commit(void);
void forget(void);                              /* the change, instead of commit() */
int journal_open(uint32_t number);
int journal_recover(uint32_t number);

/* alloc.c: parts of a change */
uint8_t* super_change(void);
uint64_t blocks_take(uint64_t near, uint32_t want, uint32_t* got);              /* in one piece. 0: none left */
int blocks_give(uint64_t block, uint32_t count);
uint32_t inode_take(uint32_t near, int dir);    /* 0: none left */
int inode_give(uint32_t number, int dir);
int group_has_super(uint32_t group);                /* a copy of it, and of the table of groups */
int count_free(void);                           /* the superblock's numbers, from those of the groups */

/* node.c: parts of a change, too */
typedef struct { uint32_t number; uint8_t* raw; } node_t;
int node_open(uint32_t number, node_t* n);      /* only one that AO OS can change */
void node_seal(const node_t* n);                /* after each change to n->raw */
int node_add(node_t* n, uint32_t at, uint64_t block, uint32_t count);           /* blocks after its last one */
int node_cut(node_t* n);                        /* gives its last piece back. 1, 0: it had none, -1 */
int node_swap(node_t* a, node_t* b);            /* what is in them */
int node_grow(node_t* n, const uint8_t* data, uint32_t len);    /* writes data to its end */

/* entry.c: likewise */
int entry_add(uint32_t dir, const char* name, uint32_t number, int kind);
int entry_remove(uint32_t dir, const char* name);
void dir_block(uint8_t* b, uint32_t number, uint32_t parent, uint32_t seed);
int dir_make(node_t* n, uint32_t parent);
int dir_empty(uint32_t number);

/* write.c */
int orphan_finish(void);                        /* a file that was being deleted when the power went */

#endif
