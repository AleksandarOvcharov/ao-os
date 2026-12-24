/* The installer's dialogue; the formatting itself is in format.c. */
#include "installer_internal.h"
#include "block_cache.h"
#include "bootlayout.h"
#include "keyboard.h"
#include "klog.h"
#include "smp.h"
#include "commands.h"
#include "fat.h"
#include "fs.h"
#include "system.h"
#include "timer.h"

static installer_fs_t selected_fs = INSTALLER_FS_FAT16;

/* AO OS is installed on the disk it was started from, where the boot loader and the kernel are already, or
 * on the computer's own eMMC or NVMe drive if the user picks that. Any other disk is left alone. */
static uint32_t source, target;

#define UEFI_LOADER "/EFI/BOOT/BOOTX64.EFI"
static char loader[65536];                      /* formatting takes it away from the disk */
static uint32_t loader_size;

static unsigned char choose(char from, char to) {
    for (;;) {
        unsigned char c = keyboard_getchar();
        if (c >= from && c <= to) { terminal_putchar((char)c); terminal_writestring("\n"); return c; }
        cpu_halt();
    }
}

int installer_detect_disk(void) {
    target = disk_boot();
    if (target == DISK_NONE) {
        terminal_writestring("ERROR: AO OS did not start from a disk it can write to\n");
        return INSTALLER_NO_DISK;
    }
    source = target;
    uint32_t choices[] = { source, DISK_MMC, DISK_NVME };
    char last = '1';
    for (int i = 1; i < 3; i++) {
        if (choices[i] == source || !disk_is_available(choices[i])) continue;
        if (last == '1') terminal_writestring("\nWhere to?\n  1. The disk AO OS started from\n");
        choices[++last - '1'] = choices[i];
        disk_select(choices[i]);
        terminal_writestring("  "); terminal_putchar(last);
        terminal_writestring(choices[i] == DISK_MMC ? ". This computer's internal storage (eMMC, " : ". This computer's internal storage (NVMe, ");
        print_uint32(disk_get_sector_count() / 2048);
        terminal_writestring(" MB). Windows or any other system on it is ERASED\n");
    }
    if (last > '1') {
        terminal_writestring("Selection [1-"); terminal_putchar(last); terminal_writestring("]: ");
        target = choices[choose('1', last) - '1'];
    }
    disk_select(target);
    if (disk_get_sector_count() == 0) {
        terminal_writestring("ERROR: The disk does not tell its size\n");
        return INSTALLER_NO_DISK;
    }
    terminal_writestring(target < 2 ? "Installing on: the ATA disk, " : target == DISK_MMC ? "Installing on: the internal eMMC, " :
                         target == DISK_NVME ? "Installing on: the internal NVMe drive, " : "Installing on: the USB disk, ");
    print_uint32(disk_get_sector_count() / 2048);
    terminal_writestring(" MB\n");
    return INSTALLER_OK;
}

int installer_prepare_disk(void) {
    /* The boot loader and the kernel are in front of the volume, in sectors it counts as reserved. */
    static uint8_t sector[SECTOR_SIZE];
    for (uint32_t s = 0; source != target && s < BOOT_RESERVED_SECTORS; s++) {
        disk_select(source);
        if (disk_read_sector(s, sector) != 0) return INSTALLER_READ_ERROR;
        disk_select(target);
        if (disk_write_sector(s, sector) != 0) return INSTALLER_WRITE_ERROR;
    }
    disk_select(target);
    terminal_writestring("Preserving AO boot area... OK\n");
    return INSTALLER_OK;
}

static const fat_format_t* format_of(installer_fs_t fs) {
    return fs == INSTALLER_FS_FAT12 ? &format_fat12 : (fs == INSTALLER_FS_FAT16 ? &format_fat16 : &format_fat32);
}

int installer_format_filesystem_as(installer_fs_t fs) {
    disk_select(target);
    selected_fs = fs;
    return format_volume(format_of(fs));
}

int installer_format_filesystem(void) { return installer_format_filesystem_as(selected_fs); }

static installer_fs_t choose_filesystem(void) {
    terminal_writestring("\nChoose filesystem:\n"
                         "  1. FAT12 (compatibility)\n"
                         "  2. FAT16 (recommended)\n"
                         "  3. FAT32 (large volumes)\n"
                         "Selection [1-3]: ");
    unsigned char c = choose('1', '3');
    return c == '1' ? INSTALLER_FS_FAT12 : (c == '2' ? INSTALLER_FS_FAT16 : INSTALLER_FS_FAT32);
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
    if (installer_detect_disk() != INSTALLER_OK) return INSTALLER_NO_DISK;
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring("WARNING: This will erase all data on this disk!\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    if (!ask("Are you sure you want to continue?")) {
        terminal_writestring("Installation cancelled.\n");
        return INSTALLER_CANCELLED;
    }
    selected_fs = choose_filesystem();
    int desktop = ask("Start the desktop at boot?");

    loader_size = 0;
    if (fs_read(UEFI_LOADER, loader, &loader_size, sizeof loader) != 0) loader_size = 0;
    if (installer_prepare_disk() != INSTALLER_OK) return failed("Installer disk preparation failed");
    if (installer_format_filesystem() != INSTALLER_OK) return failed("Installer filesystem format failed");
    terminal_writestring("Copying the system files...\n");
    disk_set_boot(target);
    fs_init();                                  /* mounts the new volume and makes them */
    if (!fat_available() || !fs_system_ready()) return failed("Installer could not copy the system files");
    if (fs_create("/etc/aode.cfg", desktop ? "boot=1\n" : "boot=0\n", 7) != 0) return failed("Installer could not write /etc/aode.cfg");

    if (loader_size) {
        fs_mkdir("/EFI");
        fs_mkdir("/EFI/BOOT");
        if (fs_create(UEFI_LOADER, loader, loader_size) != 0) return failed("Installer could not write the UEFI loader");
    }

    terminal_writestring("Kernel preserved in reserved area.\n");
    terminal_writestring("Bootloader preserved and BPB installed.\n");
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
