/* Writing an empty FAT volume behind the boot area. */
#include "installer_internal.h"
#include "bootlayout.h"

static uint8_t sector_buffer[SECTOR_SIZE];
static layout_t layout;
static uint32_t start, sectors;                 /* the volume, on the disk that is selected */

int volume_read(uint32_t lba, uint8_t* buffer) { return disk_read_sector(start + lba, buffer); }
int volume_write(uint32_t lba, const uint8_t* buffer) { return disk_write_sector(start + lba, buffer); }

void put16(uint8_t* p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
void put32(uint8_t* p, uint32_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

void put_short_ebpb(uint8_t* boot, uint32_t serial, const char* type_name) {
    boot[36] = 0x80;
    boot[38] = 0x29;
    put32(&boot[39], serial);
    memcpy(&boot[43], "AO OS      ", 11);
    memcpy(&boot[54], type_name, 8);
}

static int refuse(const fat_format_t* f, const char* why) {
    terminal_writestring("ERROR: Disk is too "); terminal_writestring(why);
    terminal_writestring(" for "); terminal_writestring(f->name);
    terminal_writestring(*why == 'l' ? " - choose FAT32\n" : "\n");
    return INSTALLER_UNSUPPORTED;
}

static int calculate_layout(const fat_format_t* f) {
    uint32_t volume = sectors;
    uint32_t root = ((uint32_t)f->root_entries * 32 + 511) / 512;
    if (volume <= BOOT_RESERVED_SECTORS + root + 100) return refuse(f, "small");

    /* FAT32 on a big disk: larger clusters, or its tables alone take gigabytes. */
    uint32_t per = f->sectors_per_cluster;
    while (!f->root_entries && per < 64 && volume / per > 1u << 20) per *= 2;

    uint32_t fat = 1;
    for (int i = 0; i < 16; i++) {
        /* As the FAT grows the volume may stop having room for data: bail out
         * instead of letting the subtraction underflow. */
        if (BOOT_RESERVED_SECTORS + root + 2 * fat >= volume) return refuse(f, "small");
        uint32_t clusters = (volume - BOOT_RESERVED_SECTORS - root - 2 * fat) / per;
        uint32_t next = (f->fat_bytes(clusters) + 511) / 512;
        if (next == fat) break;
        fat = next;
    }
    uint32_t first_data = BOOT_RESERVED_SECTORS + 2 * fat + root;
    if (first_data >= volume) return refuse(f, "small");
    uint32_t clusters = (volume - first_data) / per;
    if (clusters < f->min_clusters) return refuse(f, "small");
    if (clusters > f->max_clusters) return refuse(f, "large");

    layout.cluster_sectors = per;
    layout.volume_sectors = volume;
    layout.fat_sectors = fat;
    layout.root_sectors = root;
    layout.first_data_sector = first_data;
    return INSTALLER_OK;
}

/* Keep the executable bytes of the AO boot sector, replacing only the
 * BPB/EBPB window that stage1.asm leaves free. */
static int write_boot_sector(const fat_format_t* f) {
    uint32_t total = layout.volume_sectors;
    uint8_t* b = sector_buffer;
    if (volume_read(0, b) != 0) return INSTALLER_READ_ERROR;
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    memcpy(&b[3], "AOOS2.0 ", 8);
    put16(&b[11], 512); b[13] = (uint8_t)layout.cluster_sectors;
    put16(&b[14], BOOT_RESERVED_SECTORS); b[16] = 2;
    put16(&b[17], f->root_entries);
    put16(&b[19], total < 65536 ? (uint16_t)total : 0);
    b[21] = 0xF8;
    put16(&b[24], 63); put16(&b[26], 255); put32(&b[28], start);
    put32(&b[32], total >= 65536 ? total : 0);
    f->boot_fields(b, &layout);
    b[510] = 0x55; b[511] = 0xAA;
    if (volume_write(0, b) != 0) return INSTALLER_WRITE_ERROR;
    return f->extra_sectors ? f->extra_sectors() : INSTALLER_OK;
}

static int write_zeros(uint32_t lba, uint32_t count) {
    static uint8_t zeros[DISK_MOST * SECTOR_SIZE];           /* not const: that would be in the kernel's file */
    for (uint32_t n; count; lba += n, count -= n) {
        n = count < DISK_MOST ? count : DISK_MOST;
        if (disk_write(start + lba, n, zeros) != 0) return INSTALLER_WRITE_ERROR;
    }
    return INSTALLER_OK;
}

static int initialize_fats(const fat_format_t* f) {
    for (uint32_t copy = 0; copy < 2; copy++) {
        uint32_t base = BOOT_RESERVED_SECTORS + copy * layout.fat_sectors;
        memset(sector_buffer, 0, sizeof(sector_buffer));
        f->first_entries(sector_buffer);
        if (volume_write(base, sector_buffer) != 0 || write_zeros(base + 1, layout.fat_sectors - 1) != INSTALLER_OK) return INSTALLER_WRITE_ERROR;
    }
    return INSTALLER_OK;
}

static uint32_t root_area(void) { return BOOT_RESERVED_SECTORS + 2 * layout.fat_sectors; }

int format_plan(const fat_format_t* f, uint32_t from, uint32_t count) {
    start = from;
    sectors = count;
    return calculate_layout(f);
}

int format_volume(const fat_format_t* f) {
    int result;
    terminal_writestring("Writing "); terminal_writestring(f->name); terminal_writestring(" filesystem...\n");
    if ((result = write_boot_sector(f)) != INSTALLER_OK) return result;
    if ((result = initialize_fats(f)) != INSTALLER_OK) return result;
    if (write_zeros(root_area(), layout.root_sectors) != INSTALLER_OK ||
        (f->root_cluster && write_zeros(layout.first_data_sector, layout.cluster_sectors) != INSTALLER_OK)) return INSTALLER_WRITE_ERROR;
    memset(sector_buffer, 0, sizeof(sector_buffer));            /* the volume's name, first in the root */
    memcpy(sector_buffer, "AO OS      \x08", 12);
    if (volume_write(f->root_cluster ? layout.first_data_sector : root_area(), sector_buffer) != 0) return INSTALLER_WRITE_ERROR;
    terminal_writestring("Filesystem formatted successfully.\n");
    return INSTALLER_OK;
}
