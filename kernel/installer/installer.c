/* Installing AO OS: its steps, one after the other. The questions are in ask.c and in apps/window/install.c. */
#include "installer_internal.h"
#include "block_cache.h"
#include "klog.h"
#include "ext4.h"
#include "fat.h"
#include "fs.h"
#include "process.h"
#include "system.h"
#include "timer.h"

#define UEFI_LOADER "/EFI/BOOT/BOOTX64.EFI"
#define BOOT_VOLUME 32768u                      /* 16 MB for UEFI's loader, in front of an ext4 volume; 16 is also the least for that */
static char loader[65536];                      /* formatting takes it away from the disk */
static uint32_t loader_size;

static volatile int stage, restart;
static volatile uint32_t done, all;             /* of this stage */
static void (*tell)(int stage);

static void next(int s) {
    done = all = 0;
    stage = s;
    if (tell) tell(s);
}

void installer_progress(uint32_t so_far, uint32_t of) { all = of; done = so_far; }

install_state_t installer_state(void) {
    static const uint8_t from[] = { 0, 0, 15, 50, 95, 100, 100 };
    int s = stage;
    uint32_t of = all, part = s == INSTALL_FILES ? (uint32_t)fs_system_percent() : of ? (uint32_t)((uint64_t)done * 100 / of) : 0;
    if (part > 100) part = 100;                 /* read while the stage changed */
    return (install_state_t){ s, from[s] + (int)((from[s + 1] - from[s]) * part / 100) };
}

void installer_restart(void) { restart = 1; }

static const fat_format_t* format_of(int kind) {
    return kind == INSTALL_FAT12 ? &format_fat12 : kind == INSTALL_FAT32 ? &format_fat32 : &format_fat16;     /* FAT16 also in front of ext4 */
}

static int plan(const install_place_t* p, int kind) {
    if (kind == INSTALL_EXT4 && p->sectors < 2 * BOOT_VOLUME) return TOO_SMALL;
    return format_plan(format_of(kind), p->start, kind == INSTALL_EXT4 ? BOOT_VOLUME : p->sectors);
}

static int load(const char* path) { return fs_read(path, loader, &loader_size, sizeof loader); }

int installer_places(install_place_t* out) {
    uint32_t previous = disk_selected();
    loader_size = 0;
    if (load(UEFI_LOADER) != 0 && load(FS_BOOT UEFI_LOADER) != 0) loader_size = 0;
    int n = find_places(out, loader_size != 0);
    for (int i = 0; i < n; i++)
        for (int kind = 0; kind < INSTALL_KINDS; kind++) {
            int r = plan(&out[i], kind);
            if (r == INSTALLER_OK) out[i].fits |= 1u << kind;
            if (r == TOO_LARGE) out[i].too_large |= 1u << kind;
        }
    disk_select(previous);
    return n;
}

static int failed(int why, const char* text) {
    klog_error(text);
    return why;
}

static int install(const install_place_t* p, int kind, int desktop) {
    int ext4 = kind == INSTALL_EXT4, r;
    next(INSTALL_BOOT);
    if ((r = copy_boot_area(p)) != INSTALLER_OK) return failed(r, "Installer disk preparation failed");
    next(INSTALL_FORMAT);
    if (plan(p, kind) != INSTALLER_OK) return INSTALL_REFUSED;
    if ((r = format_volume(format_of(kind))) != INSTALLER_OK) return failed(r, "Installer filesystem format failed");
    if (ext4) {
        uint8_t id[16];
        make_id(id);
        if (ext4_format(p->disk, p->start + BOOT_VOLUME, p->sectors - BOOT_VOLUME, id) != 0) return failed(INSTALL_WRITE_ERROR, "Installer filesystem format failed");
    }
    if ((r = write_table(p)) != INSTALLER_OK) return failed(r, "Installer could not write the partition table");

    disk_set_boot(p->disk, p->start, p->sectors);
    fs_system_restart();
    next(INSTALL_FILES);
    fs_init();                                  /* mounts the new volume and makes them */
    if (!fat_available() || (strncmp(fs_get_type(), "ext4", 4) == 0) != ext4 || !fs_system_ready()) return failed(INSTALL_WRITE_ERROR, "Installer could not copy the system files");

    next(INSTALL_FINISH);
    if (fs_create("/etc/aode.cfg", desktop ? "boot=1\n" : "boot=0\n", 7) != 0) return failed(INSTALL_WRITE_ERROR, "Installer could not write /etc/aode.cfg");
    if (loader_size) {
        fs_mkdir(ext4 ? FS_BOOT "/EFI" : "/EFI");
        fs_mkdir(ext4 ? FS_BOOT "/EFI/BOOT" : "/EFI/BOOT");
        if (fs_create(ext4 ? FS_BOOT UEFI_LOADER : UEFI_LOADER, loader, loader_size) != 0) return failed(INSTALL_WRITE_ERROR, "Installer could not write the UEFI loader");
    }
    klog_info("Installation completed successfully");
    return INSTALLER_OK;
}

/* A disk may be gone by now, and another could have its number: only what is offered now is written to. */
static int still_there(const install_place_t* where) {
    install_place_t now[INSTALL_MOST];
    for (int n = installer_places(now); n-- > 0; ) if (memcmp(&now[n], where, sizeof *where) == 0) return 1;
    return 0;
}

int installer_run(const install_place_t* where, int kind, int desktop, void (*told)(int stage)) {
    uint32_t previous = disk_selected();
    if (kind < 0 || kind >= INSTALL_KINDS || !still_there(where) || !(where->fits & 1u << kind)) return INSTALL_REFUSED;
    tell = told;
    restart = 0;
    int r = install(where, kind, desktop);
    if (r == INSTALLER_OK) {
        next(INSTALL_DONE);
        /* The lock stays: what others have open is of the old volume. */
        for (int ticks = (told ? 3 : 30) * TIMER_HZ; ticks > 0 && !restart; ticks -= TIMER_HZ / 10) timer_wait(TIMER_HZ / 10);
        system_reboot();
    }
    /* The installer writes to the disk past the cache: the mounted filesystem gets its drive back, and what the cache
     * has may be from the other disk or old. */
    disk_select(previous);
    block_cache_invalidate();
    stage = INSTALL_IDLE;
    return r;
}
