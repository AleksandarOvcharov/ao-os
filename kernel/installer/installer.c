/* The installer's dialogue; where it goes is in place.c, the formatting itself in format.c. */
#include "installer_internal.h"
#include "block_cache.h"
#include "keyboard.h"
#include "klog.h"
#include "smp.h"
#include "commands.h"
#include "ext4.h"
#include "fat.h"
#include "fs.h"
#include "system.h"
#include "timer.h"

static place_t target;

#define UEFI_LOADER "/EFI/BOOT/BOOTX64.EFI"
#define BOOT_VOLUME 32768u                      /* 16 MB for UEFI's loader, in front of an ext4 volume; 16 is also the least for that */
static char loader[65536];                      /* formatting takes it away from the disk */
static uint32_t loader_size;

static int load(const char* path) { return fs_read(path, loader, &loader_size, sizeof loader); }

unsigned char installer_choose(char from, char to) {
    for (;;) {
        unsigned char c = keyboard_getchar();
        if (c >= from && c <= to) { terminal_putchar((char)c); terminal_writestring("\n"); return c; }
        cpu_halt();
    }
}

/* *ext4: that behind a small FAT volume. */
static const fat_format_t* choose_filesystem(int* ext4) {
    terminal_writestring("\nChoose filesystem:\n"
                         "  1. FAT12 (compatibility)\n"
                         "  2. FAT16 (recommended)\n"
                         "  3. FAT32 (large volumes)\n"
                         "  4. ext4 (files survive a power cut; Linux's filesystem)\n"
                         "Selection [1-4]: ");
    unsigned char c = installer_choose('1', '4');
    *ext4 = c == '4';
    return c == '1' ? &format_fat12 : c == '3' ? &format_fat32 : &format_fat16;
}

static int ask(const char* question) {
    terminal_writestring(question);
    terminal_writestring(" (y/n): ");
    for (;;) {
        unsigned char c = keyboard_getchar() | 0x20;            /* lower case */
        if (c == 'y' || c == 'n') { terminal_putchar((char)c); terminal_writestring("\n"); return c == 'y'; }
        cpu_halt();
    }
}

static int failed(const char* why) {
    klog_error(why);
    return INSTALLER_WRITE_ERROR;
}

static int run_install(void) {
    terminal_writestring("\n================ AO OS Installer ================\n");
    loader_size = 0;
    if (load(UEFI_LOADER) != 0 && load(FS_BOOT UEFI_LOADER) != 0) loader_size = 0;
    if (choose_place(&target, loader_size != 0) != INSTALLER_OK) return INSTALLER_NO_DISK;
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(target.how == FREE_SPACE ? "WARNING: This changes the partition table. Have a copy of what matters on this disk!\n"
                                                  : target.start && target.how == IN_PLACE ? "WARNING: This will erase all data of AO OS!\n" : "WARNING: This will erase all data on this disk!\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    if (!ask("Are you sure you want to continue?")) {
        terminal_writestring("Installation cancelled.\n");
        return INSTALLER_CANCELLED;
    }
    int ext4;
    const fat_format_t* format = choose_filesystem(&ext4);
    if (ext4 && target.sectors < 2 * BOOT_VOLUME) {
        terminal_writestring("ERROR: Disk is too small for ext4\n");
        return INSTALLER_UNSUPPORTED;
    }
    if (format_plan(format, target.start, ext4 ? BOOT_VOLUME : target.sectors) != INSTALLER_OK) return INSTALLER_UNSUPPORTED;
    int desktop = ask("Start the desktop at boot?");

    if (copy_boot_area(&target) != INSTALLER_OK) return failed("Installer disk preparation failed");
    if (format_volume(format) != INSTALLER_OK) return failed("Installer filesystem format failed");
    if (ext4) {
        uint8_t id[16];
        terminal_writestring("Writing ext4 filesystem...\n");
        make_id(id);
        if (ext4_format(target.disk, target.start + BOOT_VOLUME, target.sectors - BOOT_VOLUME, id) != 0) return failed("Installer filesystem format failed");
    }
    if (write_table(&target) != INSTALLER_OK) return failed("Installer could not write the partition table");
    terminal_writestring("Copying the system files...\n");
    disk_set_boot(target.disk, target.start, target.sectors);
    fs_init();                                  /* mounts the new volume and makes them */
    if (!fat_available() || (strncmp(fs_get_type(), "ext4", 4) == 0) != ext4 || !fs_system_ready()) return failed("Installer could not copy the system files");
    if (fs_create("/etc/aode.cfg", desktop ? "boot=1\n" : "boot=0\n", 7) != 0) return failed("Installer could not write /etc/aode.cfg");

    if (loader_size) {
        fs_mkdir(ext4 ? FS_BOOT "/EFI" : "/EFI");
        fs_mkdir(ext4 ? FS_BOOT "/EFI/BOOT" : "/EFI/BOOT");
        if (fs_create(ext4 ? FS_BOOT UEFI_LOADER : UEFI_LOADER, loader, loader_size) != 0) return failed("Installer could not write the UEFI loader");
    }

    terminal_writestring("Kernel preserved in reserved area.\n");
    terminal_writestring("Bootloader preserved and BPB installed.\n");
    if (target.how == FREE_SPACE) terminal_writestring("If another system starts, choose this disk's AO OS or UEFI entry in the firmware's boot menu.\n");
    terminal_writestring("Installation complete. Rebooting in 3 seconds...\n");
    klog_info("Installation completed successfully");
    timer_wait(300);
    system_reboot();
    return INSTALLER_OK;
}

/* The installer writes to the disk past the cache. When it returns
 * (i.e. it failed - success reboots), give the mounted filesystem its drive
 * back and drop cached sectors, which may be from the other disk or stale. */
int installer_run(void) {
    uint32_t previous = disk_selected();
    int result = run_install();
    disk_select(previous);
    block_cache_invalidate();
    return result;
}
