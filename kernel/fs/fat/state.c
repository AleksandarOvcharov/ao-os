/* State of the mounted volume. */
#include "fat_internal.h"

fat_bpb_t bpb;

fat_type_t type;

uint32_t total_sectors;

uint32_t fat_size;

uint32_t root_sectors;

uint32_t first_data;

uint32_t cluster_count;

uint32_t root_cluster;

uint32_t current_cluster;

uint16_t fsinfo_sector;

uint16_t backup_boot_sector;

uint8_t mounted_drive;

char cwd[FS_MAX_FILENAME] = "/";

fs_file_info_t file_list[MAX_DIR_ENTRIES];
