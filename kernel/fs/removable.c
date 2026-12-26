/* USB sticks and disks: each is mounted at /usb, /usb2 or /usb3 while it is plugged in */
#include "fs_internal.h"
#include "disk.h"
#include "partition.h"
#include "usb.h"

static uint32_t on[FAT_VOLUMES];                /* the disk of each volume, or 0; volume 0 is not ours */
static uint32_t seen;

static const char* const places[FAT_VOLUMES] = { 0, "/usb", "/usb2", "/usb3" };

static int is_mounted(uint32_t disk) {
    fat_use(0);
    if (fat_available() && fat_disk() == disk) return 1;
    for (int v = 1; v < FAT_VOLUMES; v++) if (on[v] == disk) return 1;
    return 0;
}

static int slot;                                /* where mount_any() puts a volume, and with what it is read */
static const vfs_ops_t* ops;

static int mount_any(uint32_t disk, uint32_t start, int kind) {
    if (fat_mount(slot, disk, start, kind) == 0) { fat_ops[slot].name = fatfs_name(); ops = &fat_ops[slot]; }
    else if (ext4_mount(slot, disk, start, kind) == 0) { ext4_ops[slot].name = ext4_name(); ops = &ext4_ops[slot]; }
    else return -1;
    return 0;
}

int removable_changed(void) { return seen != usb_disk_changes(); }

void removable_update(void) {
    if (!removable_changed()) return;
    seen = usb_disk_changes();
    cache_forget();
    for (int v = 1; v < FAT_VOLUMES; v++) {
        if (!on[v] || disk_is_available(on[v])) continue;
        vfs_umount(places[v]);
        on[v] = 0;
    }
    for (uint32_t disk = usb_disk_next(1); disk; disk = usb_disk_next(disk)) {
        for (slot = 1; slot < FAT_VOLUMES && on[slot]; ) slot++;
        if (slot == FAT_VOLUMES) return;
        if (!is_mounted(disk) && partition_find(disk, mount_any) == 0 && vfs_mount(places[slot], ops) == 0) on[slot] = disk;
    }
}

void removable_init(void) {
    memset(on, 0, sizeof on);
    seen = 0;                                   /* the first change is number 1 */
    removable_update();
}
