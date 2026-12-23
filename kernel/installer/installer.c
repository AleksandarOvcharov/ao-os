/* The installer's dialogue; the formatting itself is in format.c. */
#include "installer_internal.h"
#include "block_cache.h"
#include "keyboard.h"
#include "klog.h"
#include "apps.h"
#include "commands.h"
#include "fat.h"
#include "system.h"
#include "timer.h"

static installer_fs_t selected_fs = INSTALLER_FS_FAT16;

/* AO OS is installed on the disk it was started from: the boot loader and the kernel are there already.
 * Any other disk is left alone. */
static uint32_t target;

int installer_detect_disk(void) {
    target = disk_boot();
    if (target == DISK_NONE) {
        terminal_writestring("ERROR: AO OS did not start from a disk it can write to\n");
        return INSTALLER_NO_DISK;
    }
    disk_select(target);
    if (disk_get_sector_count() == 0) {
        terminal_writestring("ERROR: The disk does not tell its size\n");
        return INSTALLER_NO_DISK;
    }
    terminal_writestring(target < 2 ? "Installing on: the ATA disk, " : "Installing on: the USB disk, ");
    print_uint32(disk_get_sector_count() / 2048);
    terminal_writestring(" MB\n");
    return INSTALLER_OK;
}

int installer_prepare_disk(void) {
    /* Do not erase sectors 0..511: the running image's stage2 and kernel are
       intentionally stored there and are described as FAT reserved sectors. */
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
    for (;;) {
        unsigned char c = keyboard_getchar();
        if (c >= '1' && c <= '3') {
            terminal_putchar((char)c);
            terminal_writestring("\n");
            return c == '1' ? INSTALLER_FS_FAT12 : (c == '2' ? INSTALLER_FS_FAT16 : INSTALLER_FS_FAT32);
        }
        asm volatile("hlt");
    }
}

static int ask(const char* question) {
    terminal_writestring(question);
    terminal_writestring(" (y/n): ");
    for (;;) {
        unsigned char c = keyboard_getchar() | 0x20;            /* lower case */
        if (c == 'y' || c == 'n') { terminal_putchar((char)c); terminal_writestring("\n"); return c == 'y'; }
        asm volatile("hlt");
    }
}

/* The new volume is mounted with the kernel's own FAT driver, which copies the programs in. */
static int install_apps(void) {
    fat_init();
    if (!fat_available()) return INSTALLER_WRITE_ERROR;
    terminal_writestring("Copying programs...\n");
    return apps_install(fat_create) == app_count ? INSTALLER_OK : INSTALLER_WRITE_ERROR;
}

/* The desktop's settings (kernel/aode/core/config.c). The new volume is mounted by now. */
static int write_desktop_config(int boot) {
    const char* text = boot ? "boot=1\n" : "boot=0\n";
    return fat_create("aode.cfg", text, (uint32_t)strlen(text)) == 0 ? INSTALLER_OK : INSTALLER_WRITE_ERROR;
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

    if (installer_prepare_disk() != INSTALLER_OK) return failed("Installer disk preparation failed");
    if (installer_format_filesystem() != INSTALLER_OK) return failed("Installer filesystem format failed");
    if (write_welcome_files() != INSTALLER_OK) return failed("Installer welcome file creation failed");
    if (install_apps() != INSTALLER_OK) {
        fat_init();
        return failed("Installer could not copy the programs");
    }
    if (write_desktop_config(desktop) != INSTALLER_OK) {
        fat_init();
        return failed("Installer could not write aode.cfg");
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
