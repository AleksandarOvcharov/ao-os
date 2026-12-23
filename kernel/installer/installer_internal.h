#ifndef INSTALLER_INTERNAL_H
#define INSTALLER_INTERNAL_H

/* Private to kernel/installer/.
 *
 *   installer.c  the dialogue with the user
 *   format.c     writing an empty volume and the welcome files
 *   fat12.c, fat16.c, fat32.c   what differs between the three */

#include "installer.h"
#include "disk.h"
#include "string.h"
#include "vga.h"

#define SECTOR_SIZE 512

typedef struct {
    uint32_t volume_sectors, fat_sectors, root_sectors, first_data_sector;
} layout_t;

typedef struct {
    const char* name;
    uint16_t root_entries;            /* 0: the root is a cluster chain */
    uint8_t sectors_per_cluster;
    uint32_t min_clusters, max_clusters;
    uint32_t root_cluster;            /* 0 for a fixed root area */
    uint32_t eoc;
    uint32_t (*fat_bytes)(uint32_t clusters);
    void (*first_entries)(uint8_t* fat_sector);              /* entries 0, 1 (and the root) */
    void (*set_entry)(uint8_t* fat_sector, uint32_t cluster, uint32_t value);
    void (*boot_fields)(uint8_t* boot_sector, const layout_t* l);   /* from offset 22 on */
    int (*extra_sectors)(void);       /* optional, after the boot sector */
} fat_format_t;

extern const fat_format_t format_fat12, format_fat16, format_fat32;

void put16(uint8_t* p, uint16_t v);
void put32(uint8_t* p, uint32_t v);
/* The tail of a FAT12/16 boot sector (offset 36 on). */
void put_short_ebpb(uint8_t* boot_sector, uint32_t serial, const char* type_name);

int format_volume(const fat_format_t* f);
int write_welcome_files(void);

#endif
