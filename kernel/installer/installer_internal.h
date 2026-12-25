#ifndef INSTALLER_INTERNAL_H
#define INSTALLER_INTERNAL_H

/* Private to kernel/installer/.
 *
 *   installer.c  the dialogue with the user
 *   place.c      the disk, its boot area and its partition table
 *   format.c     writing an empty volume
 *   fat12.c, fat16.c, fat32.c   what differs between the three */

#include "installer.h"
#include "disk.h"
#include "string.h"
#include "vga.h"

#define SECTOR_SIZE 512

typedef enum { IN_PLACE, WHOLE_DISK, FREE_SPACE } how_t;
typedef struct { uint32_t disk, start, sectors; how_t how; } place_t;

unsigned char installer_choose(char from, char to);      /* waits for one of these keys */
int choose_place(place_t* target, int has_loader);
int copy_boot_area(const place_t* target);
int write_table(const place_t* target);
void make_id(uint8_t id[16]);

typedef struct {
    uint32_t cluster_sectors, volume_sectors, fat_sectors, root_sectors, first_data_sector;
} layout_t;

typedef struct {
    const char* name;
    uint16_t root_entries;            /* 0: the root is a cluster chain */
    uint8_t sectors_per_cluster;      /* the least */
    uint32_t min_clusters, max_clusters;
    uint32_t root_cluster;            /* 0 for a fixed root area */
    uint32_t (*fat_bytes)(uint32_t clusters);
    void (*first_entries)(uint8_t* fat_sector);              /* entries 0, 1 (and the root) */
    void (*boot_fields)(uint8_t* boot_sector, const layout_t* l);   /* from offset 22 on */
    int (*extra_sectors)(void);       /* optional, after the boot sector */
} fat_format_t;

extern const fat_format_t format_fat12, format_fat16, format_fat32;

void put16(uint8_t* p, uint16_t v);
void put32(uint8_t* p, uint32_t v);
/* The tail of a FAT12/16 boot sector (offset 36 on). */
void put_short_ebpb(uint8_t* boot_sector, uint32_t serial, const char* type_name);

/* Where the volume will be, and whether it can be this one: says why not. Writes nothing. */
int format_plan(const fat_format_t* f, uint32_t start, uint32_t sectors);
int format_volume(const fat_format_t* f);
/* Sectors count from the start of the volume. */
int volume_read(uint32_t lba, uint8_t* buffer);
int volume_write(uint32_t lba, const uint8_t* buffer);

#endif
