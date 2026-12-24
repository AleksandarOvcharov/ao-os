/* The installer's dialogue; where it goes is in place.c, the formatting itself in format.c. */
#include "installer_internal.h"
#include "block_cache.h"
#include "keyboard.h"
#include "klog.h"
#include "smp.h"
#include "commands.h"
#include "fat.h"
#include "fs.h"
#include "system.h"
#include "timer.h"

static place_t target;

#define UEFI_LOADER "/EFI/BOOT/BOOTX64.EFI"
static char loader[65536];                      /* formatting takes it away from the disk */
static uint32_t loader_size;

unsigned char installer_choose(char from, char to) {
    for (;;) {
        unsigned char c = keyboard_getchar();
        if (c >= from && c <= to) { terminal_putchar((char)c); terminal_writestring("\n"); return c; }
        cpu_halt();
    }
}

static const fat_format_t* choose_filesystem(void) {
    terminal_writestring("\nChoose filesystem:\n"
                         "  1. FAT12 (compatibility)\n"
                         "  2. FAT16 (recommended)\n"
                         "  3. FAT32 (large volumes)\n"
                         "Selection [1-3]: ");
    unsigned char c = installer_choose('1', '3');
    return c == '1' ? &format_fat12 : c == '2' ? &format_fat16 : &format_fat32;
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
    if (fs_read(UEFI_LOADER, loader, &loader_size, sizeof loader) != 0) loader_size = 0;
    if (choose_place(&target, loader_size != 0) != INSTALLER_OK) return INSTALLER_NO_DISK;
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK));
    terminal_writestring(target.how == FREE_SPACE ? "WARNING: This changes the partition table. Have a copy of what matters on this disk!\n"
                                                  : target.start && target.how == IN_PLACE ? "WARNING: This will erase all data of AO OS!\n" : "WARNING: This will erase all data on this disk!\n");
    terminal_setcolor(vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK));
    if (!ask("Are you sure you want to continue?")) {
        terminal_writestring("Installation cancelled.\n");
        return INSTALLER_CANCELLED;
    }
    const fat_format_t* format = choose_filesystem();
    if (format_plan(format, target.start, target.sectors) != INSTALLER_OK) return INSTALLER_UNSUPPORTED;
    int desktop = ask("Start the desktop at boot?");

    if (copy_boot_area(&target) != INSTALLER_OK) return failed("Installer disk preparation failed");
    if (format_volume(format) != INSTALLER_OK) return failed("Installer filesystem format failed");
    if (write_table(&target) != INSTALLER_OK) return failed("Installer could not write the partition table");
    terminal_writestring("Copying the system files...\n");
    disk_set_boot(target.disk, target.start, target.sectors);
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
