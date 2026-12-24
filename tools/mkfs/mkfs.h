#ifndef MKFS_H
#define MKFS_H

#include "../hostio.h"
#include <stdint.h>
#include <string.h>

#define SS 512u

typedef struct {
    int type;                 /* 12 / 16 / 32 */
    uint32_t total;           /* sectors */
    uint32_t reserved, nfats, fat_sectors;
    uint32_t root_entries, root_sectors;
    uint32_t spc, clusters, first_data;
    uint32_t fsinfo, backup;  /* FAT32 only */
    uint8_t media;
    uint16_t spt, heads;
} layout_t;

static inline void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* layout.c */
uint32_t default_spc(int type, uint32_t total);
int compute(layout_t* l, uint32_t spc);

/* boot.c */
void build_boot_sector(const layout_t* l, uint8_t* b, const char* label, uint32_t volid);

#endif
