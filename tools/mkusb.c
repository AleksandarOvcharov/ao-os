/* mkusb IMAGE STAGE1 LOADER: puts AO OS's boot code back into the boot sector of a FAT image that mkfs-ao made, and the
 * UEFI loader in it as /EFI/BOOT/BOOTX64.EFI, with the kernel's own FAT driver. */
#include "hostio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "block_cache.h"
#include "disk.h"
#include "fat.h"
#include "klog.h"

static FILE* image;
static uint32_t sectors;

uint32_t disk_boot(void) { return DISK_NONE; }
void disk_boot_volume(uint32_t* start, uint32_t* sectors) { *start = *sectors = 0; }
int disk_is_available(uint32_t d) { return d == 0; }
uint32_t disk_get_sector_count(void) { return sectors; }
void disk_select(uint32_t d) { (void)d; }
uint32_t disk_selected(void) { return 0; }
int disk_read_sector(uint32_t lba, uint8_t* b) {
    return host_seek(image, (int64_t)lba * 512, SEEK_SET) == 0 && fread(b, 1, 512, image) == 512 ? 0 : -1;
}
int disk_write_sector(uint32_t lba, const uint8_t* b) {
    return host_seek(image, (int64_t)lba * 512, SEEK_SET) == 0 && fwrite(b, 1, 512, image) == 512 && fflush(image) == 0 ? 0 : -1;
}
int disk_read(uint32_t lba, uint32_t count, uint8_t* b) { for (; count; count--, lba++, b += 512) if (disk_read_sector(lba, b) != 0) return -1; return 0; }
int disk_write(uint32_t lba, uint32_t count, const uint8_t* b) { for (; count; count--, lba++, b += 512) if (disk_write_sector(lba, b) != 0) return -1; return 0; }
void klog(log_level_t level, const char* m) { (void)level; (void)m; }
void klog_info(const char* m) { (void)m; }
void klog_debug(const char* m) { (void)m; }
void klog_warn(const char* m) { fprintf(stderr, "mkusb: %s\n", m); }
void klog_error(const char* m) { fprintf(stderr, "mkusb: %s\n", m); }

static char* load(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    char* data = malloc(1 << 20);
    *size = data ? fread(data, 1, 1 << 20, f) : 0;
    fclose(f);
    return data;
}

int main(int argc, char** argv) {
    if (argc != 4) { fprintf(stderr, "usage: %s IMAGE STAGE1 LOADER\n", argv[0]); return 2; }
    size_t code_size, loader_size;
    char* code = load(argv[2], &code_size);
    char* loader = load(argv[3], &loader_size);
    image = fopen(argv[1], "r+b");
    if (!image) { perror(argv[1]); return 1; }
    host_seek(image, 0, SEEK_END);
    sectors = (uint32_t)(host_tell(image) / 512);

    uint8_t boot[512];
    if (code_size != 512 || disk_read_sector(0, boot) != 0) { fprintf(stderr, "mkusb: bad boot sector\n"); return 1; }
    memcpy(boot, code, 3);                      /* the jump over the volume's numbers, which stay */
    memcpy(boot + 90, code + 90, 512 - 90);
    if (disk_write_sector(0, boot) != 0) { fprintf(stderr, "mkusb: cannot write\n"); return 1; }

    block_cache_init();
    fat_init();
    if (!fat_available() || fat_mkdir("EFI") != 0 || fat_chdir("EFI") != 0 || fat_mkdir("BOOT") != 0 || fat_chdir("BOOT") != 0 ||
        fat_create("BOOTX64.EFI", loader, loader_size) != 0) { fprintf(stderr, "mkusb: cannot write the loader\n"); return 1; }
    return fclose(image) == 0 ? 0 : 1;
}
