/* Writing an empty FAT volume behind the boot area, then the welcome files. */
#include "installer_internal.h"
#include "bootlayout.h"

static uint8_t sector_buffer[SECTOR_SIZE];
static layout_t layout;
static const fat_format_t* format;       /* of the volume just written */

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
    uint32_t volume = disk_get_sector_count();
    uint32_t root = ((uint32_t)f->root_entries * 32 + 511) / 512;
    if (volume <= BOOT_RESERVED_SECTORS + root + 100) return refuse(f, "small");

    uint32_t fat = 1;
    for (int i = 0; i < 16; i++) {
        /* As the FAT grows the volume may stop having room for data: bail out
         * instead of letting the subtraction underflow. */
        if (BOOT_RESERVED_SECTORS + root + 2 * fat >= volume) return refuse(f, "small");
        uint32_t clusters = (volume - BOOT_RESERVED_SECTORS - root - 2 * fat) / f->sectors_per_cluster;
        uint32_t next = (f->fat_bytes(clusters) + 511) / 512;
        if (next == fat) break;
        fat = next;
    }
    uint32_t first_data = BOOT_RESERVED_SECTORS + 2 * fat + root;
    if (first_data >= volume) return refuse(f, "small");
    uint32_t clusters = (volume - first_data) / f->sectors_per_cluster;
    if (clusters < f->min_clusters) return refuse(f, "small");
    if (clusters > f->max_clusters) return refuse(f, "large");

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
    if (disk_read_sector(0, b) != 0) return INSTALLER_READ_ERROR;
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    memcpy(&b[3], "AOOS2.0 ", 8);
    put16(&b[11], 512); b[13] = f->sectors_per_cluster;
    put16(&b[14], BOOT_RESERVED_SECTORS); b[16] = 2;
    put16(&b[17], f->root_entries);
    put16(&b[19], total < 65536 ? (uint16_t)total : 0);
    b[21] = 0xF8;
    put16(&b[24], 63); put16(&b[26], 255); put32(&b[28], 0);
    put32(&b[32], total >= 65536 ? total : 0);
    f->boot_fields(b, &layout);
    b[510] = 0x55; b[511] = 0xAA;
    if (disk_write_sector(0, b) != 0) return INSTALLER_WRITE_ERROR;
    return f->extra_sectors ? f->extra_sectors() : INSTALLER_OK;
}

static int write_zero(uint32_t lba) {
    memset(sector_buffer, 0, sizeof(sector_buffer));
    return disk_write_sector(lba, sector_buffer) == 0 ? INSTALLER_OK : INSTALLER_WRITE_ERROR;
}

static int initialize_fats(const fat_format_t* f) {
    for (uint32_t copy = 0; copy < 2; copy++) {
        uint32_t base = BOOT_RESERVED_SECTORS + copy * layout.fat_sectors;
        for (uint32_t s = 0; s < layout.fat_sectors; s++) {
            memset(sector_buffer, 0, sizeof(sector_buffer));
            if (s == 0) f->first_entries(sector_buffer);
            if (disk_write_sector(base + s, sector_buffer) != 0) return INSTALLER_WRITE_ERROR;
        }
    }
    return INSTALLER_OK;
}

static uint32_t root_area(void) { return BOOT_RESERVED_SECTORS + 2 * layout.fat_sectors; }

int format_volume(const fat_format_t* f) {
    int result = calculate_layout(f);
    if (result != INSTALLER_OK) return result;
    format = f;
    terminal_writestring("Writing "); terminal_writestring(f->name); terminal_writestring(" filesystem...\n");
    if ((result = write_boot_sector(f)) != INSTALLER_OK) return result;
    if ((result = initialize_fats(f)) != INSTALLER_OK) return result;
    for (uint32_t s = 0; s < layout.root_sectors; s++)
        if (write_zero(root_area() + s) != INSTALLER_OK) return INSTALLER_WRITE_ERROR;
    if (f->root_cluster)
        for (uint32_t s = 0; s < f->sectors_per_cluster; s++)
            if (write_zero(layout.first_data_sector + s) != INSTALLER_OK) return INSTALLER_WRITE_ERROR;
    terminal_writestring("Filesystem formatted successfully.\n");
    return INSTALLER_OK;
}

static void make_entry(uint8_t* e, const char* base, const char* ext, uint32_t cluster, uint32_t size) {
    memset(e, 0, 32);                        /* cluster_high stays 0: small numbers */
    memset(e, ' ', 11);
    memcpy(e, base, strlen(base));
    memcpy(e + 8, ext, strlen(ext));
    e[11] = 0x20;
    put16(e + 26, (uint16_t)cluster);
    put32(e + 28, size);
}

static void make_volume_entry(uint8_t* e) {
    memset(e, 0, 32); memcpy(e, "AO OS      ", 11); e[11] = 0x08;
}

static int write_file(uint32_t cluster, const char* text) {
    memset(sector_buffer, 0, sizeof(sector_buffer));
    memcpy(sector_buffer, text, strlen(text));
    uint32_t lba = layout.first_data_sector + (cluster - 2) * format->sectors_per_cluster;
    return disk_write_sector(lba, sector_buffer) == 0 ? INSTALLER_OK : INSTALLER_WRITE_ERROR;
}

int write_welcome_files(void) {
    const char* welcome="Welcome to AO OS!\r\n\r\nThe disk is formatted and ready.\r\nTry: ls, cat README.TXT, edit test.txt\r\n";
    const char* readme="AO OS persistent storage\r\nSupported formats: FAT12, FAT16 and FAT32.\r\n";
    uint32_t c1 = format->root_cluster ? format->root_cluster + 1 : 2, c2 = c1 + 1;
    uint32_t root_sector = format->root_cluster ? layout.first_data_sector : root_area();
    if (disk_read_sector(root_sector, sector_buffer) != 0) return INSTALLER_READ_ERROR;
    make_volume_entry(sector_buffer);
    make_entry(sector_buffer + 32, "WELCOME", "TXT", c1, strlen(welcome));
    make_entry(sector_buffer + 64, "README", "TXT", c2, strlen(readme));
    if (disk_write_sector(root_sector, sector_buffer) != 0) return INSTALLER_WRITE_ERROR;
    if (write_file(c1, welcome) != INSTALLER_OK || write_file(c2, readme) != INSTALLER_OK)
        return INSTALLER_WRITE_ERROR;
    for (uint32_t copy = 0; copy < 2; copy++) {
        uint32_t base = BOOT_RESERVED_SECTORS + copy * layout.fat_sectors;
        if (disk_read_sector(base, sector_buffer) != 0) return INSTALLER_READ_ERROR;
        format->set_entry(sector_buffer, c1, format->eoc);
        format->set_entry(sector_buffer, c2, format->eoc);
        if (disk_write_sector(base, sector_buffer) != 0) return INSTALLER_WRITE_ERROR;
    }
    terminal_writestring("Welcome files created.\n");
    return INSTALLER_OK;
}
