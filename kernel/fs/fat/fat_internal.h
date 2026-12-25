#ifndef FAT_INTERNAL_H
#define FAT_INTERNAL_H

/* Private to kernel/fs/fat/. */

#include "fat.h"
#include "fs.h"
#include "disk.h"
#include "vfs.h"
#include "block_cache.h"
#include "string.h"
#include "klog.h"

/* From here on sectors count from the start of the volume, which may be a partition. */
#define disk_read_sector(lba, buffer) block_cache_read_sector(volume_start + (lba), buffer)

#define disk_write_sector(lba, buffer) block_cache_write_sector(volume_start + (lba), buffer)

#define disk_read(lba, count, buffer) block_cache_read(volume_start + (lba), count, buffer)

#define disk_write(lba, count, buffer) block_cache_write(volume_start + (lba), count, buffer)

#define SECTOR_SIZE 512

#define DIR_ENTRY_SIZE 32

#define ATTR_DIRECTORY 0x10

#define ATTR_VOLUME_ID 0x08

#define ATTR_LFN 0x0F

/* nt_reserved, as Windows has it: an 8.3 name that is shown in small letters */
#define LOWER_NAME 0x08

#define LOWER_EXT 0x10

#define MAX_DIR_ENTRIES 512

typedef struct {
    uint8_t jump[3]; char oem[8]; uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster; uint16_t reserved_sectors;
    uint8_t fat_count; uint16_t root_entries; uint16_t total16;
    uint8_t media; uint16_t fat16_size; uint16_t sectors_per_track;
    uint16_t heads; uint32_t hidden; uint32_t total32;
} __attribute__((packed)) fat_bpb_t;

typedef struct {
    char name[8]; char ext[3]; uint8_t attr; uint8_t nt_reserved;
    uint8_t create_tenths; uint16_t create_time, create_date, access_date;
    uint16_t cluster_high; uint16_t modify_time, modify_date;
    uint16_t cluster_low; uint32_t size;
} __attribute__((packed)) fat_dir_entry_t;

/* What differs between FAT12, FAT16 and FAT32 (fat12.c, fat16.c, fat32.c). */
typedef struct {
    fat_type_t type;
    const char* name;
    uint32_t eoc;          /* written to end a chain */
    uint32_t eoc_min;      /* this and above end a chain */
    int wide_clusters;     /* directory entries use cluster_high */
    /* Entry `cluster` of the FAT starting at sector fat_start; 0 or -1. */
    int (*read_entry)(uint32_t fat_start, uint32_t cluster, uint32_t* value);
    int (*write_entry)(uint32_t fat_start, uint32_t cluster, uint32_t value);
    /* Optional: extra boot sector fields (sets root_cluster), 0 or -1. */
    int (*mount)(const uint8_t* boot_sector);
    /* Optional: clusters were taken (delta < 0) or freed. */
    void (*allocation_changed)(int delta, uint32_t next_free);
} fat_variant_t;

extern const fat_variant_t fat12_variant, fat16_variant, fat32_variant;
extern const fat_variant_t* variant;       /* of the mounted volume */

extern fat_bpb_t bpb;
extern fat_type_t type;
extern uint32_t total_sectors;
extern uint32_t fat_size;
extern uint32_t root_sectors;
extern uint32_t first_data;
extern uint32_t cluster_count;
extern uint32_t root_cluster;
extern uint32_t current_cluster;
extern uint32_t next_free;                  /* every cluster below it is taken */
extern uint32_t volume_start;
extern uint32_t mounted_disk;
extern char cwd[FS_MAX_FILENAME];
extern fs_file_info_t file_list[MAX_DIR_ENTRIES + VFS_MAX_MOUNTS];
uint32_t entry_cluster(const fat_dir_entry_t* e);
void set_entry_cluster(fat_dir_entry_t* e, uint32_t c);
int is_eoc(uint32_t c);
int valid_data_cluster(uint32_t c);
int checked_next(uint32_t c, uint32_t* next, int* terminal);
uint32_t cluster_sector(uint32_t c);
uint32_t fat_get(uint32_t cluster);
int fat_set(uint32_t cluster, uint32_t value);
uint32_t alloc_cluster(void);        /* with what was in it before */
int clear_cluster(uint32_t c);
void free_chain(uint32_t c);
int dir_read(uint32_t dir, int index, fat_dir_entry_t* e);
int dir_write(uint32_t dir, int index, const fat_dir_entry_t* e);
void make_sfn(const char* input, char out[11]);
int find_entry(uint32_t dir, const char* name, fat_dir_entry_t* out, int* out_index);
int free_entries(uint32_t dir, int count);
/* lfn.c: directories by name. */
int list_entry(uint32_t dir, int* next, fat_dir_entry_t* e, char name[FS_MAX_FILENAME]);
int add_entry(uint32_t dir, const char* name, fat_dir_entry_t* e);
int remove_entry(uint32_t dir, int index);
int fat_available(void);

#endif
