/* Which disk AO OS goes to, and which part of it. */
#include "installer_internal.h"
#include "ahci.h"
#include "bootinfo.h"
#include "bootlayout.h"
#include "crypto.h"
#include "entropy.h"
#include "gpt.h"

#define FIRST_PARTITION 2048u                   /* 1 MB, as everybody does it */
#define LEAST_SPACE     131072u                 /* 64 MB */

/* AO OS is installed on the disk it was started from, where the boot loader and the kernel are already, or
 * on one of the computer's own disks if the user picks that. Any other disk is left alone. */
static install_place_t source;

static const char* name_of(uint32_t disk) {
    return disk < 2 ? "ATA disk" : disk == DISK_MMC ? "internal eMMC" : disk == DISK_NVME ? "internal NVMe drive" :
           disk >= DISK_SATA ? "internal SATA disk" : "USB disk";
}

static void add(install_place_t* p, uint32_t disk, uint32_t start, uint32_t sectors, int how) {
    memset(p, 0, sizeof *p);
    disk_select(disk);
    *p = (install_place_t){ .disk = disk, .start = start, .sectors = sectors, .disk_sectors = disk_get_sector_count(), .how = how };
    strcpy(p->name, name_of(disk));
}

int find_places(install_place_t* out, int has_loader) {
    uint32_t start, sectors, boot = disk_boot();
    if (boot == DISK_NONE) return 0;
    disk_boot_volume(&start, &sectors);
    if (sectors == 0) return 0;                 /* the disk does not tell its size */
    add(&source, boot, start, sectors, INSTALL_HERE);
    out[0] = source;
    int n = 1;
    for (uint32_t disk = DISK_MMC; disk < DISK_SATA + AHCI_DISKS && n < INSTALL_MOST; disk++) {
        if (disk == boot || !disk_is_available(disk)) continue;
        disk_select(disk);
        sectors = disk_get_sector_count();
        if (sectors >= LEAST_SPACE) add(&out[n++], disk, FIRST_PARTITION, (sectors - 2 * FIRST_PARTITION) & ~(FIRST_PARTITION - 1), INSTALL_WHOLE_DISK);
        /* Next to another system only UEFI finds AO OS: the first sector stays as it is. */
        if (n < INSTALL_MOST && *BOOT_ACPI && has_loader && gpt_open() && (sectors = gpt_free(&start)) >= LEAST_SPACE) add(&out[n++], disk, start, sectors, INSTALL_FREE_SPACE);
    }
    return n;
}

/* The boot loader and the kernel are in front of the volume, in sectors it counts as reserved. */
int copy_boot_area(const install_place_t* target) {
    static uint8_t piece[DISK_MOST * SECTOR_SIZE];
    _Static_assert(BOOT_RESERVED_SECTORS % DISK_MOST == 0, "whole pieces");
    for (uint32_t s = 0; target->how != INSTALL_HERE && s < BOOT_RESERVED_SECTORS; s += DISK_MOST) {
        disk_select(source.disk);
        if (disk_read(source.start + s, DISK_MOST, piece) != 0) return INSTALL_READ_ERROR;
        disk_select(target->disk);
        if (disk_write(target->start + s, DISK_MOST, piece) != 0) return INSTALL_WRITE_ERROR;
        installer_progress(s + DISK_MOST, BOOT_RESERVED_SECTORS);
    }
    disk_select(target->disk);
    return INSTALLER_OK;
}

void make_id(uint8_t id[16]) {
    if (random_bytes(id, 16) != 0)
        for (int i = 0; i < 16; i++) id[i] = (uint8_t)(arch_cycles() * 0x9E3779B97F4A7C15ull >> 56);     /* only has to differ from others */
    id[7] = (id[7] & 0x0F) | 0x40;
    id[8] = (id[8] & 0x3F) | 0x80;
}

/* The volume becomes a partition, once it is there. */
int write_table(const install_place_t* target) {
    uint8_t sector[SECTOR_SIZE], id[16];
    if (target->how == INSTALL_HERE) return INSTALLER_OK;
    make_id(id);
    if (target->how == INSTALL_WHOLE_DISK) gpt_new(id);
    else if (!gpt_open()) return INSTALL_READ_ERROR;
    make_id(id);
    if (gpt_add(target->start, target->sectors, id) != 0) return INSTALL_WRITE_ERROR;
    if (target->how == INSTALL_FREE_SPACE) return INSTALLER_OK;
    if (volume_read(0, sector) != 0) return INSTALL_READ_ERROR;
    memset(sector + 3, 0, 87);                  /* no volume here, only where it starts (stage1.asm) */
    put32(sector + 28, target->start);
    gpt_protect(sector);
    return disk_write_sector(0, sector) == 0 ? INSTALLER_OK : INSTALL_WRITE_ERROR;
}
