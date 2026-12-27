/* The boot menu: a program draws it, this starts it and does what was chosen. */
#include "window.h"
#include "ao/bootmenu.h"
#include "aob.h"
#include "bootinfo.h"
#include "bootlayout.h"
#include "disk.h"
#include "fs.h"
#include "gfx.h"
#include "klog.h"
#include "process.h"
#include "string.h"
#include "system.h"

/* stage2 has its resolution behind this mark, at the start of its first sector (bootloader/stage2.asm). */
#define MARK    "AOSC"
#define MARK_AT 2

static int keep_screen(int number) {
    uint8_t sector[512];
    uint32_t start, sectors, before;
    fs_lock();
    uint32_t disk = disk_boot();
    int r = -1;
    if (disk != DISK_NONE) {
        disk_boot_volume(&start, &sectors);
        before = disk_selected();
        disk_select(disk);
        if (disk_read_sector(start + 1, sector) == 0 && memcmp(sector + MARK_AT, MARK, 4) == 0) {
            sector[MARK_AT + 4] = (uint8_t)number;
            r = disk_write_sector(start + 1, sector) == 0 ? disk_flush() : -1;
        }
        disk_select(before);
    }
    fs_unlock();
    return r;
}

static char* put_number(char* p, uint32_t n) {
    char digits[10];
    int k = 0;
    do digits[k++] = (char)('0' + n % 10); while (n /= 10);
    while (k) *p++ = digits[--k];
    *p = '\0';
    return p;
}

int boot_menu(void) {
    int first = aode_boot_wanted() ? MENU_DESKTOP : MENU_SHELL, how = 0;
    if (!gfx_width()) return MENU_SHELL;
    char line[64] = "aode menu ";
    char* p = put_number(line + strlen(line), (uint32_t)first);
    *p++ = ' ';
    p = put_number(p, aode_config.color);
    strcpy(p, *BOOT_ACPI ? " 0" : " 1");        /* on UEFI the firmware chooses the resolution */
    int pid = aob_start(FS_BIN "aode.aob", line, 0);
    if (pid < 0) return first;
    process_set_foreground((uint64_t)pid);
    process_waitpid((uint64_t)pid, &how, 0);
    process_set_foreground(0);
    if (gfx_take_dirty()) terminal_repaint();
    if (how >= MENU_SCREEN && how < MENU_SCREEN + MENU_SCREENS_COUNT) {
        if (keep_screen(how - MENU_SCREEN) == 0) system_reboot();
        klog_error("The resolution could not be written to the disk");
        return first;
    }
    return how == MENU_SHELL || how == MENU_DESKTOP || how == MENU_INSTALL ? how : MENU_SHELL;
}
