/* Finding and mounting a FAT volume. */
#include "fat_internal.h"
#include "gpt.h"

/* The volume that starts at this sector of the disk. */
static int mount_at(uint32_t disk, uint32_t start) {
    uint8_t sector[SECTOR_SIZE];
    type = FAT_TYPE_NONE;
    disk_select(disk);
    volume_start = start;
    if (disk_read_sector(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xAA) return -1;
    memcpy(&bpb, sector, sizeof(bpb));
    if (bpb.bytes_per_sector != 512 || !bpb.sectors_per_cluster || !bpb.fat_count || !bpb.reserved_sectors) return -1;
    total_sectors = bpb.total16 ? bpb.total16 : bpb.total32;
    fat_size = bpb.fat16_size ? bpb.fat16_size : *(uint32_t*)&sector[36];
    root_sectors = ((uint32_t)bpb.root_entries * 32 + 511) / 512;
    first_data = bpb.reserved_sectors + bpb.fat_count * fat_size + root_sectors;
    if (!fat_size || total_sectors <= first_data) return -1;
    cluster_count = (total_sectors - first_data) / bpb.sectors_per_cluster;
    /* The cluster count alone decides the variant. */
    variant = cluster_count < 4085 ? &fat12_variant : (cluster_count < 65525 ? &fat16_variant : &fat32_variant);
    root_cluster = 0;                        /* FAT12/16: a fixed area */
    if (variant->mount && variant->mount(sector) != 0) return -1;
    type = variant->type;
    current_cluster = root_cluster;
    next_free = 2;
    mounted_disk = disk; cwd[0] = '/'; cwd[1] = 0; return 0;
}

int fat_mount(int volume, uint32_t disk) {
    uint8_t sector[SECTOR_SIZE];
    fat_use(volume);
    if (mount_at(disk, 0) == 0) return 0;
    volume_start = 0;                        /* no volume in the first sector: a partition table? */
    if (disk_read_sector(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xAA) return -1;
    for (const uint8_t* p = sector + 446; p < sector + 510; p += 16) {
        uint32_t start;
        memcpy(&start, p + 8, 4);
        int fat = p[4] == 0x01 || p[4] == 0x04 || p[4] == 0x06 || p[4] == 0x0B || p[4] == 0x0C || p[4] == 0x0E;
        if (fat && start && mount_at(disk, start) == 0) return 0;
    }
    int n = gpt_open();
    for (int efi = 0; efi < 2; efi++)            /* the firmware's own partition, which is often the first, only if there is no other */
        for (int i = 0; i < n; i++) {
            uint32_t start, sectors;
            if (gpt_is_efi(i) == efi && gpt_partition(i, &start, &sectors) == 0 && mount_at(disk, start) == 0) return 0;
        }
    return -1;
}

void fat_init(void) {
    fat_use(0);
    block_cache_invalidate();                /* the installer writes past it */
    uint32_t candidates[] = { disk_boot(), 0, 1 }, start, sectors;
    disk_boot_volume(&start, &sectors);
    type = FAT_TYPE_NONE;
    for (int i = 0; i < 3 && type == FAT_TYPE_NONE; i++) if (disk_is_available(candidates[i])) mount_at(candidates[i], i ? 0 : start);
    if (type == FAT_TYPE_NONE) { disk_select(0); mounted_disk = DISK_NONE; return; }
    char message[40] = "";
    strcat(message, variant->name);
    strcat(message, " filesystem initialized");
    klog_info(message);
}

int fat_available(void) { return type != FAT_TYPE_NONE; }

fat_type_t fat_get_type(void) { return type; }

uint32_t fat_disk(void) { return mounted_disk; }

void fat_get_disk_info(uint32_t* total_kb, uint32_t* used_kb, uint32_t* free_kb) {
    uint32_t free = 0; for (uint32_t c=2; c<cluster_count+2; c++) if (fat_get(c)==0) free++;
    uint32_t bytes = bpb.sectors_per_cluster * 512; *total_kb = cluster_count * bytes / 1024; *free_kb = free * bytes / 1024; *used_kb = *total_kb - *free_kb;
}
