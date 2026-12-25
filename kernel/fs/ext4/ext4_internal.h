#ifndef EXT4_INTERNAL_H
#define EXT4_INTERNAL_H

/* Private to kernel/fs/ext4/. */

#include "ext4.h"
#include "string.h"

#define SECTOR_SIZE 512
#define MAX_BLOCK   4096
#define ROOT_INODE  2

typedef struct {
    uint32_t disk, start;           /* where the volume is */
    uint32_t block_size, inode_size, group_size;    /* bytes: of a block, an inode, a group's descriptor */
    uint32_t inodes, inodes_per_group;
    uint64_t blocks, free_blocks, groups_at;        /* groups_at: the block where the descriptors begin */
    uint32_t dir;                   /* the current directory's inode */
    char cwd[FS_MAX_FILENAME];
} volume_t;

extern volume_t* vol;

typedef struct {
    uint16_t mode;
    uint32_t flags;
    uint64_t size;
    uint8_t map[60];                /* where its blocks are, or the text of a short link */
} inode_t;

#define MODE_KIND 0xF000
#define MODE_DIR  0x4000
#define MODE_FILE 0x8000
#define MODE_LINK 0xA000

#define FLAG_ENCRYPTED 0x800u
#define FLAG_EXTENTS   0x80000u

/* volume.c. All return 0 or -1. */
int block_read(uint64_t block, uint32_t offset, void* out, uint32_t len);      /* inside one block */

/* inode.c */
int inode_read(uint32_t number, inode_t* node);
int inode_data(const inode_t* node, uint64_t offset, void* out, uint32_t len);  /* all of it is before the end of the file */

/* dir.c */
int path_find(const char* path, uint32_t* number, inode_t* node);               /* follows links */

#endif
