/* Which disk AO OS goes to, and which part of it. */
#include "installer_internal.h"
#include "ahci.h"
#include "bootinfo.h"
#include "bootlayout.h"
#include "commands.h"
#include "crypto.h"
#include "entropy.h"
#include "gpt.h"

#define FIRST_PARTITION 2048u                   /* 1 MB, as everybody does it */
#define LEAST_SPACE     131072u                 /* 64 MB */

/* AO OS is installed on the disk it was started from, where the boot loader and the kernel are already, or
 * on one of the computer's own disks if the user picks that. Any other disk is left alone. */
static place_t source;

static const char* name_of(uint32_t disk) {
    return disk < 2 ? "ATA disk" : disk == DISK_MMC ? "internal eMMC" : disk == DISK_NVME ? "internal NVMe drive" :
           disk >= DISK_SATA ? "internal SATA disk" : "USB disk";
}

static void print_size(uint32_t sectors, const char* after) {
    print_uint32(sectors / 2048);
    terminal_writestring(" MB");
    terminal_writestring(after);
}

int choose_place(place_t* target, int has_loader) {
    source.disk = disk_boot();
    if (source.disk == DISK_NONE) {
        terminal_writestring("ERROR: AO OS did not start from a disk it can write to\n");
        return INSTALLER_NO_DISK;
    }
    disk_boot_volume(&source.start, &source.sectors);
    place_t places[9] = { source };             /* one key each */
    int n = 1;
    for (uint32_t disk = DISK_MMC; disk < DISK_SATA + AHCI_DISKS && n < 8; disk++) {
        uint32_t start, sectors;
        if (disk == source.disk || !disk_is_available(disk)) continue;
        disk_select(disk);
        sectors = disk_get_sector_count();
        if (sectors >= LEAST_SPACE) places[n++] = (place_t){ disk, FIRST_PARTITION, (sectors - 2 * FIRST_PARTITION) & ~(FIRST_PARTITION - 1), WHOLE_DISK };
        /* Next to another system only UEFI finds AO OS: the first sector stays as it is. */
        if (*BOOT_ACPI && has_loader && gpt_open() && (sectors = gpt_free(&start)) >= LEAST_SPACE) places[n++] = (place_t){ disk, start, sectors, FREE_SPACE };
    }
    *target = places[0];
    if (n > 1) {
        terminal_writestring("\nWhere to?\n  1. The disk AO OS started from\n");
        for (int i = 1; i < n; i++) {
            disk_select(places[i].disk);
            terminal_writestring("  "); terminal_putchar((char)('1' + i));
            terminal_writestring(places[i].how == FREE_SPACE ? ". Free space on this computer's internal storage (" : ". This computer's internal storage (");
            terminal_writestring(places[i].disk == DISK_MMC ? "eMMC, " : places[i].disk == DISK_NVME ? "NVMe, " : "SATA, ");
            if (places[i].how == FREE_SPACE) print_size(places[i].sectors, "). What else is on it stays\n");
            else print_size(disk_get_sector_count(), "). Windows or any other system on it is ERASED\n");
        }
        terminal_writestring("Selection [1-"); terminal_putchar((char)('0' + n)); terminal_writestring("]: ");
        *target = places[installer_choose('1', (char)('0' + n)) - '1'];
    }
    if (target->sectors == 0) {
        terminal_writestring("ERROR: The disk does not tell its size\n");
        return INSTALLER_NO_DISK;
    }
    terminal_writestring(target->how == FREE_SPACE ? "Installing on: free space of the " : "Installing on: the ");
    terminal_writestring(name_of(target->disk)); terminal_writestring(", ");
    print_size(target->sectors, "\n");
    return INSTALLER_OK;
}

/* The boot loader and the kernel are in front of the volume, in sectors it counts as reserved. */
int copy_boot_area(const place_t* target) {
    static uint8_t piece[DISK_MOST * SECTOR_SIZE];
    _Static_assert(BOOT_RESERVED_SECTORS % DISK_MOST == 0, "whole pieces");
    for (uint32_t s = 0; target->how != IN_PLACE && s < BOOT_RESERVED_SECTORS; s += DISK_MOST) {
        disk_select(source.disk);
        if (disk_read(source.start + s, DISK_MOST, piece) != 0) return INSTALLER_READ_ERROR;
        disk_select(target->disk);
        if (disk_write(target->start + s, DISK_MOST, piece) != 0) return INSTALLER_WRITE_ERROR;
    }
    disk_select(target->disk);
    terminal_writestring("Preserving AO boot area... OK\n");
    return INSTALLER_OK;
}

void make_id(uint8_t id[16]) {
    if (random_bytes(id, 16) != 0)
        for (int i = 0; i < 16; i++) id[i] = (uint8_t)(arch_cycles() * 0x9E3779B97F4A7C15ull >> 56);     /* only has to differ from others */
    id[7] = (id[7] & 0x0F) | 0x40;
    id[8] = (id[8] & 0x3F) | 0x80;
}

/* The volume becomes a partition, once it is there. */
int write_table(const place_t* target) {
    uint8_t sector[SECTOR_SIZE], id[16];
    if (target->how == IN_PLACE) return INSTALLER_OK;
    make_id(id);
    if (target->how == WHOLE_DISK) gpt_new(id);
    else if (!gpt_open()) return INSTALLER_READ_ERROR;
    make_id(id);
    if (gpt_add(target->start, target->sectors, id) != 0) return INSTALLER_WRITE_ERROR;
    if (target->how == FREE_SPACE) return INSTALLER_OK;
    if (volume_read(0, sector) != 0) return INSTALLER_READ_ERROR;
    memset(sector + 3, 0, 87);                  /* no volume here, only where it starts (stage1.asm) */
    put32(sector + 28, target->start);
    gpt_protect(sector);
    return disk_write_sector(0, sector) == 0 ? INSTALLER_OK : INSTALLER_WRITE_ERROR;
}
