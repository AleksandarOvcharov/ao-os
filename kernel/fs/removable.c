/* USB sticks and disks: each is mounted at /usb, /usb2 or /usb3 while it is plugged in */
#include "fs_internal.h"
#include "disk.h"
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

void removable_update(void) {
    if (seen == usb_disk_changes()) return;
    seen = usb_disk_changes();
    for (int v = 1; v < FAT_VOLUMES; v++) {
        if (!on[v] || disk_is_available(on[v])) continue;
        vfs_umount(places[v]);
        on[v] = 0;
    }
    for (uint32_t disk = usb_disk_next(1); disk; disk = usb_disk_next(disk)) {
        int v = 1;
        while (v < FAT_VOLUMES && on[v]) v++;
        if (v == FAT_VOLUMES) return;
        if (is_mounted(disk) || fat_mount(v, disk) != 0) continue;
        fat_ops[v].name = fatfs_name();
        if (vfs_mount(places[v], &fat_ops[v]) == 0) on[v] = disk;
    }
}

void removable_init(void) {
    memset(on, 0, sizeof on);
    seen = 0;                                   /* the first change is number 1 */
    removable_update();
}
