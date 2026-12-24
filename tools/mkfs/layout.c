/* Where everything goes, and how big a cluster is. */
#include "mkfs.h"

static uint64_t fat_bytes(int type, uint32_t entries) {
    if (type == 12) return ((uint64_t)entries * 3 + 1) / 2;
    if (type == 16) return (uint64_t)entries * 2;
    return (uint64_t)entries * 4;
}

static int cluster_range_ok(int type, uint32_t clusters) {
    if (type == 12) return clusters >= 1 && clusters < 4085;
    if (type == 16) return clusters >= 4085 && clusters < 65525;
    return clusters >= 65525 && clusters < 0x0FFFFFF5u;
}

/* Preferred cluster size by volume size, after the FAT specification's
 * DskSizeToSecPerClus tables (which mkfs.fat also roughly follows): the
 * smallest possible clusters would give needlessly huge FATs. */
uint32_t default_spc(int type, uint32_t total) {
    if (type == 16) {
        if (total <= 32680)   return 2;      /* up to ~16 MiB */
        if (total <= 262144)  return 4;      /* 128 MiB */
        if (total <= 524288)  return 8;      /* 256 MiB */
        if (total <= 1048576) return 16;     /* 512 MiB */
        if (total <= 2097152) return 32;     /* 1 GiB */
        return 64;                           /* 2 GiB and up */
    }
    if (type == 32) {
        if (total <= 532480)   return 1;     /* up to 260 MiB */
        if (total <= 16777216) return 8;     /* 8 GiB */
        if (total <= 33554432) return 16;    /* 16 GiB */
        if (total <= 67108864) return 32;    /* 32 GiB */
        return 64;
    }
    return 1;                                /* FAT12: smallest that fits */
}

/* Fills the geometry-dependent fields; returns 0 on success. */
int compute(layout_t* l, uint32_t spc) {
    l->spc = spc;
    l->root_sectors = (l->root_entries * 32 + SS - 1) / SS;
    uint32_t fat = 1;
    for (int i = 0; i < 64; i++) {
        uint64_t used = (uint64_t)l->reserved + l->root_sectors + (uint64_t)l->nfats * fat;
        if (used >= l->total) return -1;
        uint32_t clusters = (uint32_t)((l->total - used) / spc);
        uint32_t need = (uint32_t)((fat_bytes(l->type, clusters + 2) + SS - 1) / SS);
        if (need <= fat) { l->clusters = clusters; break; }
        fat = need;
        if (i == 63) return -1;
    }
    l->fat_sectors = fat;
    l->first_data = l->reserved + l->nfats * fat + l->root_sectors;
    if (l->first_data >= l->total) return -1;
    l->clusters = (l->total - l->first_data) / spc;
    return cluster_range_ok(l->type, l->clusters) ? 0 : -1;
}
