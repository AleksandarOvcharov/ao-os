/* FAT12: 12-bit entries, two of them packed into three bytes. */
#include "fat_internal.h"

/* An entry may straddle a sector boundary: locate both of its bytes. */
static int load(uint32_t fat_start, uint32_t cluster, uint8_t sec[2][SECTOR_SIZE], uint8_t** low, uint8_t** high) {
    uint32_t offset = cluster + cluster / 2;
    uint32_t sector = fat_start + offset / SECTOR_SIZE, pos = offset % SECTOR_SIZE;
    if (disk_read_sector(sector, sec[0]) != 0) return -1;
    *low = &sec[0][pos];
    if (pos < SECTOR_SIZE - 1) { *high = &sec[0][pos + 1]; return 0; }
    if (disk_read_sector(sector + 1, sec[1]) != 0) return -1;
    *high = &sec[1][0];
    return 0;
}

static int read_entry(uint32_t fat_start, uint32_t cluster, uint32_t* value) {
    uint8_t sec[2][SECTOR_SIZE], *low, *high;
    if (load(fat_start, cluster, sec, &low, &high) != 0) return -1;
    uint16_t v = (uint16_t)(*low | ((uint16_t)*high << 8));
    *value = cluster & 1 ? v >> 4 : v & 0xFFF;
    return 0;
}

static int write_entry(uint32_t fat_start, uint32_t cluster, uint32_t value) {
    uint8_t sec[2][SECTOR_SIZE], *low, *high;
    uint32_t sector = fat_start + (cluster + cluster / 2) / SECTOR_SIZE;
    if (load(fat_start, cluster, sec, &low, &high) != 0) return -1;
    uint16_t v = (uint16_t)(*low | ((uint16_t)*high << 8));
    v = (uint16_t)(cluster & 1 ? (v & 0x000F) | (value << 4) : (v & 0xF000) | (value & 0xFFF));
    *low = (uint8_t)v;
    *high = (uint8_t)(v >> 8);
    if (high == &sec[1][0] && disk_write_sector(sector + 1, sec[1]) != 0) return -1;
    return disk_write_sector(sector, sec[0]);
}

const fat_variant_t fat12_variant = {
    FAT_TYPE_12, "FAT12", 0xFFF, 0xFF8, 0, read_entry, write_entry, 0, 0
};
