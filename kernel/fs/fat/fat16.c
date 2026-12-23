/* FAT16: 16-bit entries. */
#include "fat_internal.h"

static int read_entry(uint32_t fat_start, uint32_t cluster, uint32_t* value) {
    uint8_t sec[SECTOR_SIZE];
    uint32_t offset = cluster * 2, pos = offset % SECTOR_SIZE;
    if (disk_read_sector(fat_start + offset / SECTOR_SIZE, sec) != 0) return -1;
    *value = sec[pos] | ((uint32_t)sec[pos + 1] << 8);
    return 0;
}

static int write_entry(uint32_t fat_start, uint32_t cluster, uint32_t value) {
    uint8_t sec[SECTOR_SIZE];
    uint32_t offset = cluster * 2, pos = offset % SECTOR_SIZE;
    uint32_t sector = fat_start + offset / SECTOR_SIZE;
    if (disk_read_sector(sector, sec) != 0) return -1;
    sec[pos] = (uint8_t)value;
    sec[pos + 1] = (uint8_t)(value >> 8);
    return disk_write_sector(sector, sec);
}

const fat_variant_t fat16_variant = {
    FAT_TYPE_16, "FAT16", 0xFFFF, 0xFFF8, 0, read_entry, write_entry, 0, 0
};
