/* Formatting FAT32: the longer BPB, FSInfo and the backup boot sector. */
#include "installer_internal.h"
#include "bootlayout.h"

/* Inside the reserved area, above the largest kernel. */
#define FSINFO_SECTOR        1600
#define BACKUP_BOOT_SECTOR   1601
#define BACKUP_FSINFO_SECTOR 1602

_Static_assert(FSINFO_SECTOR >= BOOT_KERNEL_LBA + BOOT_KERNEL_MAX_SECTORS &&
               BACKUP_FSINFO_SECTOR < BOOT_RESERVED_SECTORS, "FAT32 sectors collide with the boot area");

static uint32_t fat_bytes(uint32_t clusters) { return (clusters + 2) * 4; }

static void first_entries(uint8_t* fat) {
    put32(fat, 0x0FFFFFF8);
    put32(fat + 4, 0xFFFFFFFF);
    put32(fat + 8, 0x0FFFFFFF);              /* the root directory's cluster */
}

static void set_entry(uint8_t* fat, uint32_t cluster, uint32_t value) {
    put32(fat + cluster * 4, value);
}

static void boot_fields(uint8_t* boot, const layout_t* l) {
    put16(&boot[22], 0);
    put32(&boot[36], l->fat_sectors);
    put16(&boot[40], 0);
    put16(&boot[42], 0);
    put32(&boot[44], 2);                     /* root cluster */
    put16(&boot[48], FSINFO_SECTOR);
    put16(&boot[50], BACKUP_BOOT_SECTOR);
    memset(&boot[52], 0, 12);
    boot[64] = 0x80;
    boot[66] = 0x29;
    put32(&boot[67], 0xA0200032);
    memcpy(&boot[71], "AO OS      ", 11);
    memcpy(&boot[82], "FAT32   ", 8);
}

static int extra_sectors(void) {
    uint8_t sec[SECTOR_SIZE];
    memset(sec, 0, sizeof(sec));
    put32(&sec[0], 0x41615252);
    put32(&sec[484], 0x61417272);
    put32(&sec[488], 0xFFFFFFFF);            /* free count: unknown */
    put32(&sec[492], 0xFFFFFFFF);
    put32(&sec[508], 0xAA550000);
    if (disk_write_sector(FSINFO_SECTOR, sec) != 0 ||
        disk_write_sector(BACKUP_FSINFO_SECTOR, sec) != 0) return INSTALLER_WRITE_ERROR;
    if (disk_read_sector(0, sec) != 0 || disk_write_sector(BACKUP_BOOT_SECTOR, sec) != 0)
        return INSTALLER_WRITE_ERROR;
    return INSTALLER_OK;
}

const fat_format_t format_fat32 = {
    "FAT32", 0, 1, 65525, 0x0FFFFFF5, 2, 0x0FFFFFFF, fat_bytes, first_entries, set_entry, boot_fields,
    extra_sectors
};
