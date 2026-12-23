/* Formatting FAT16. */
#include "installer_internal.h"

static uint32_t fat_bytes(uint32_t clusters) { return (clusters + 2) * 2; }

static void first_entries(uint8_t* fat) { put16(fat, 0xFFF8); put16(fat + 2, 0xFFFF); }

static void boot_fields(uint8_t* boot, const layout_t* l) {
    put16(&boot[22], (uint16_t)l->fat_sectors);
    put_short_ebpb(boot, 0xA0200016, "FAT16   ");
}

const fat_format_t format_fat16 = {
    "FAT16", 512, 2, 4085, 65524, 0, fat_bytes, first_entries, boot_fields, 0
};
