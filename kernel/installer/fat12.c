/* Formatting FAT12. */
#include "installer_internal.h"

static uint32_t fat_bytes(uint32_t clusters) { return ((clusters + 2) * 3 + 1) / 2; }

static void first_entries(uint8_t* fat) { fat[0] = 0xF8; fat[1] = 0xFF; fat[2] = 0xFF; }

static void boot_fields(uint8_t* boot, const layout_t* l) {
    put16(&boot[22], (uint16_t)l->fat_sectors);
    put_short_ebpb(boot, 0xA0200012, "FAT12   ");
}

const fat_format_t format_fat12 = {
    "FAT12", 224, 32, 1, 4084, 0, fat_bytes, first_entries, boot_fields, 0
};
