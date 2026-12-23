/* State of the volume in use, and the others' while it is. */
#include "fat_internal.h"

const fat_variant_t* variant;

fat_bpb_t bpb;

fat_type_t type;

uint32_t total_sectors;

uint32_t fat_size;

uint32_t root_sectors;

uint32_t first_data;

uint32_t cluster_count;

uint32_t root_cluster;

uint32_t current_cluster;

uint32_t next_free;

uint32_t volume_start;

uint32_t mounted_disk = DISK_NONE;

char cwd[FS_MAX_FILENAME] = "/";

fs_file_info_t file_list[MAX_DIR_ENTRIES + VFS_MAX_MOUNTS];

/* Everything above that belongs to a volume */
#define VOLUME_STATE(X) X(variant) X(bpb) X(type) X(total_sectors) X(fat_size) X(root_sectors) X(first_data) \
    X(cluster_count) X(root_cluster) X(current_cluster) X(next_free) X(volume_start) X(mounted_disk) X(cwd)

#define FIELD(x) __typeof__(x) x;
static struct { VOLUME_STATE(FIELD) } kept[FAT_VOLUMES];
static int volume;

void fat_use(int v) {
    if (v != volume) {
#define KEEP(x) memcpy(&kept[volume].x, &x, sizeof x);
#define TAKE(x) memcpy(&x, &kept[v].x, sizeof x);
        VOLUME_STATE(KEEP)
        VOLUME_STATE(TAKE)
        volume = v;
    }
    if (type != FAT_TYPE_NONE) disk_select(mounted_disk);
}
