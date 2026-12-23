/* FAT32: 28-bit entries, a root directory that is a cluster chain, and the
 * FSInfo free cluster counter. */
#include "fat_internal.h"

static uint16_t fsinfo_sector;
static uint16_t backup_boot_sector;

static int read_entry(uint32_t fat_start, uint32_t cluster, uint32_t* value) {
    uint8_t sec[SECTOR_SIZE];
    uint32_t offset = cluster * 4;
    if (disk_read_sector(fat_start + offset / SECTOR_SIZE, sec) != 0) return -1;
    *value = *(uint32_t*)&sec[offset % SECTOR_SIZE] & 0x0FFFFFFF;
    return 0;
}

static int write_entry(uint32_t fat_start, uint32_t cluster, uint32_t value) {
    uint8_t sec[SECTOR_SIZE];
    uint32_t offset = cluster * 4, sector = fat_start + offset / SECTOR_SIZE;
    if (disk_read_sector(sector, sec) != 0) return -1;
    uint32_t* entry = (uint32_t*)&sec[offset % SECTOR_SIZE];
    *entry = (*entry & 0xF0000000) | (value & 0x0FFFFFFF);    /* top bits are reserved */
    return disk_write_sector(sector, sec);
}

static int mount(const uint8_t* boot) {
    root_cluster = *(const uint32_t*)&boot[44] & 0x0FFFFFFF;
    fsinfo_sector = *(const uint16_t*)&boot[48];
    backup_boot_sector = *(const uint16_t*)&boot[50];
    return root_cluster < 2 ? -1 : 0;
}

static void adjust_sector(uint32_t sector, int delta, uint32_t next_free) {
    uint8_t data[SECTOR_SIZE];
    if (sector >= bpb.reserved_sectors || disk_read_sector(sector, data) != 0) return;
    if (*(uint32_t*)&data[0] != 0x41615252 || *(uint32_t*)&data[484] != 0x61417272 ||
        *(uint32_t*)&data[508] != 0xAA550000) return;
    uint32_t free_count = *(uint32_t*)&data[488];
    if (free_count != 0xFFFFFFFF) *(uint32_t*)&data[488] = free_count + delta;
    *(uint32_t*)&data[492] = next_free < cluster_count + 2 ? next_free : 2;
    disk_write_sector(sector, data);
}

static void allocation_changed(int delta, uint32_t next_free) {
    if (fsinfo_sector == 0 || fsinfo_sector == 0xFFFF) return;
    adjust_sector(fsinfo_sector, delta, next_free);
    if (backup_boot_sector != 0 && backup_boot_sector != 0xFFFF)
        adjust_sector((uint32_t)backup_boot_sector + 1, delta, next_free);
}

const fat_variant_t fat32_variant = {
    FAT_TYPE_32, "FAT32", 0x0FFFFFFF, 0x0FFFFFF8, 1, read_entry, write_entry, mount, allocation_changed
};
