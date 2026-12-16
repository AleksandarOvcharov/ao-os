/* Finding and mounting a FAT volume. */
#include "fat_internal.h"

static int mount_drive(int drive) {
    uint8_t sector[SECTOR_SIZE]; ata_select_drive(drive);
    /* The block cache is keyed by sector number only, so whatever it holds
     * belongs to the previously selected drive. */
    block_cache_invalidate();
    if (ata_read_sector(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xAA) return -1;
    memcpy(&bpb, sector, sizeof(bpb));
    if (bpb.bytes_per_sector != 512 || !bpb.sectors_per_cluster || !bpb.fat_count || !bpb.reserved_sectors) return -1;
    total_sectors = bpb.total16 ? bpb.total16 : bpb.total32;
    fat_size = bpb.fat16_size ? bpb.fat16_size : *(uint32_t*)&sector[36];
    root_sectors = ((uint32_t)bpb.root_entries * 32 + 511) / 512;
    first_data = bpb.reserved_sectors + bpb.fat_count * fat_size + root_sectors;
    if (!fat_size || total_sectors <= first_data) return -1;
    cluster_count = (total_sectors - first_data) / bpb.sectors_per_cluster;
    type = cluster_count < 4085 ? FAT_TYPE_12 : (cluster_count < 65525 ? FAT_TYPE_16 : FAT_TYPE_32);
    root_cluster = type == FAT_TYPE_32 ? (*(uint32_t*)&sector[44] & 0x0FFFFFFF) : 0;
    fsinfo_sector = type == FAT_TYPE_32 ? *(uint16_t*)&sector[48] : 0;
    backup_boot_sector = type == FAT_TYPE_32 ? *(uint16_t*)&sector[50] : 0;
    if (type == FAT_TYPE_32 && root_cluster < 2) return -1;
    current_cluster = type == FAT_TYPE_32 ? root_cluster : 0;
    mounted_drive = (uint8_t)drive; cwd[0] = '/'; cwd[1] = 0; return 0;
}

void fat_init(void) {
    type = FAT_TYPE_NONE;
    if (!ata_is_available()) return;
    if (mount_drive(0) != 0 && mount_drive(1) != 0) { ata_select_drive(0); block_cache_invalidate(); type = FAT_TYPE_NONE; return; }
    if (type == FAT_TYPE_12) klog_info("FAT12 filesystem initialized");
    else if (type == FAT_TYPE_16) klog_info("FAT16 filesystem initialized");
    else klog_info("FAT32 filesystem initialized");
}

int fat_available(void) { return type != FAT_TYPE_NONE; }

fat_type_t fat_get_type(void) { return type; }

void fat_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    uint32_t free = 0; for (uint32_t c=2; c<cluster_count+2; c++) if (fat_get(c)==0) free++;
    uint32_t bytes = bpb.sectors_per_cluster * 512; *total_kb = cluster_count * bytes / 1024; *free_kb = free * bytes / 1024; *used_kb = *total_kb - *free_kb;
    (void)mounted_drive;
}
