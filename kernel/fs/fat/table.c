/* The allocation table: cluster chains, allocation and FSInfo. */
#include "fat_internal.h"

uint32_t entry_cluster(const fat_dir_entry_t* e) {
    uint32_t c = e->cluster_low;
    if (type == FAT_TYPE_32) c |= (uint32_t)e->cluster_high << 16;
    return c;
}

void set_entry_cluster(fat_dir_entry_t* e, uint32_t c) {
    e->cluster_low = (uint16_t)c;
    e->cluster_high = type == FAT_TYPE_32 ? (uint16_t)(c >> 16) : 0;
}

static uint32_t eoc_value(void) {
    return type == FAT_TYPE_12 ? 0xFFF : (type == FAT_TYPE_16 ? 0xFFFF : 0x0FFFFFFF);
}

int is_eoc(uint32_t c) {
    return c >= (type == FAT_TYPE_12 ? 0xFF8 : (type == FAT_TYPE_16 ? 0xFFF8 : 0x0FFFFFF8));
}

int valid_data_cluster(uint32_t c) {
    return c >= 2 && c < cluster_count + 2;
}

/* Advance a corruption-check cursor. EOC is a normal terminal state; zero,
   reserved/bad values and references outside the data area are invalid. */
int checked_next(uint32_t c, uint32_t* next, int* terminal) {
    uint32_t value;
    if (!valid_data_cluster(c)) return -1;
    value = fat_get(c);
    if (is_eoc(value)) { *terminal = 1; *next = value; return 0; }
    if (!valid_data_cluster(value)) return -1;
    *terminal = 0; *next = value; return 0;
}

uint32_t cluster_sector(uint32_t c) {
    return first_data + (c - 2) * bpb.sectors_per_cluster;
}

uint32_t fat_get(uint32_t cluster) {
    uint8_t sec[SECTOR_SIZE];
    uint32_t offset = type == FAT_TYPE_12 ? cluster + cluster / 2 :
                      (type == FAT_TYPE_16 ? cluster * 2 : cluster * 4);
    uint32_t sector = bpb.reserved_sectors + offset / SECTOR_SIZE;
    uint32_t pos = offset % SECTOR_SIZE;
    if (ata_read_sector(sector, sec) != 0) return eoc_value();
    if (type == FAT_TYPE_12) {
        uint8_t next;
        uint16_t v;
        if (pos == 511) {
            if (ata_read_sector(sector + 1, &next) != 0) return eoc_value();
            v = sec[pos] | ((uint16_t)next << 8);
        } else v = sec[pos] | ((uint16_t)sec[pos + 1] << 8);
        return cluster & 1 ? v >> 4 : v & 0xFFF;
    }
    if (type == FAT_TYPE_16) return sec[pos] | ((uint16_t)sec[pos + 1] << 8);
    return (*(uint32_t*)&sec[pos]) & 0x0FFFFFFF;
}

static int fat_set_copy(uint32_t base, uint32_t cluster, uint32_t value) {
    uint8_t sec[SECTOR_SIZE], next[SECTOR_SIZE];
    uint32_t offset = type == FAT_TYPE_12 ? cluster + cluster / 2 :
                      (type == FAT_TYPE_16 ? cluster * 2 : cluster * 4);
    uint32_t sector = base + offset / SECTOR_SIZE, pos = offset % SECTOR_SIZE;
    if (ata_read_sector(sector, sec) != 0) return -1;
    if (type == FAT_TYPE_12) {
        uint16_t old;
        if (pos == 511) {
            if (ata_read_sector(sector + 1, next) != 0) return -1;
            old = sec[pos] | ((uint16_t)next[0] << 8);
            old = cluster & 1 ? (old & 0x000F) | (value << 4) : (old & 0xF000) | (value & 0xFFF);
            sec[pos] = (uint8_t)old; next[0] = (uint8_t)(old >> 8);
            if (ata_write_sector(sector + 1, next) != 0) return -1;
        } else {
            old = sec[pos] | ((uint16_t)sec[pos + 1] << 8);
            old = cluster & 1 ? (old & 0x000F) | (value << 4) : (old & 0xF000) | (value & 0xFFF);
            sec[pos] = (uint8_t)old; sec[pos + 1] = (uint8_t)(old >> 8);
        }
    } else if (type == FAT_TYPE_16) {
        sec[pos] = (uint8_t)value; sec[pos + 1] = (uint8_t)(value >> 8);
    } else {
        uint32_t old = *(uint32_t*)&sec[pos];
        *(uint32_t*)&sec[pos] = (old & 0xF0000000) | (value & 0x0FFFFFFF);
    }
    return ata_write_sector(sector, sec);
}

int fat_set(uint32_t cluster, uint32_t value) {
    for (uint32_t i = 0; i < bpb.fat_count; i++)
        if (fat_set_copy(bpb.reserved_sectors + i * fat_size, cluster, value) != 0) return -1;
    return 0;
}

static void fsinfo_adjust_sector(uint32_t sector, int delta, uint32_t next_free) {
    uint8_t data[SECTOR_SIZE];
    uint32_t free_count;
    if (type != FAT_TYPE_32 || sector >= bpb.reserved_sectors || ata_read_sector(sector, data) != 0) return;
    if (*(uint32_t*)&data[0] != 0x41615252 || *(uint32_t*)&data[484] != 0x61417272 ||
        *(uint32_t*)&data[508] != 0xAA550000) return;
    free_count = *(uint32_t*)&data[488];
    if (free_count != 0xFFFFFFFF) *(uint32_t*)&data[488] = free_count + delta;
    *(uint32_t*)&data[492] = next_free < cluster_count + 2 ? next_free : 2;
    ata_write_sector(sector, data);
}

static void fsinfo_adjust(int delta, uint32_t next_free) {
    if (type != FAT_TYPE_32 || fsinfo_sector == 0 || fsinfo_sector == 0xFFFF) return;
    fsinfo_adjust_sector(fsinfo_sector, delta, next_free);
    if (backup_boot_sector != 0 && backup_boot_sector != 0xFFFF)
        fsinfo_adjust_sector((uint32_t)backup_boot_sector + 1, delta, next_free);
}

uint32_t alloc_cluster(void) {
    uint8_t zero[SECTOR_SIZE]; memset(zero, 0, sizeof(zero));
    for (uint32_t c = 2; c < cluster_count + 2; c++) {
        if (fat_get(c) == 0) {
            if (fat_set(c, eoc_value()) != 0) return 0;
            for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++)
                if (ata_write_sector(cluster_sector(c) + s, zero) != 0) return 0;
            fsinfo_adjust(-1, c + 1);
            return c;
        }
    }
    return 0;
}

void free_chain(uint32_t c) {
    while (c >= 2 && c < cluster_count + 2) {
        uint32_t next = fat_get(c);
        fat_set(c, 0);
        fsinfo_adjust(1, c);
        if (is_eoc(next) || next < 2) break;
        c = next;
    }
}
