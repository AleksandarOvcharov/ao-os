/* The folders and files that AO OS itself needs: made on a disk that does not have them, renewed when they
 * are another version's, and protected from being deleted by mistake. */
#include "fs_internal.h"
#include "apps.h"
#include "utf8.h"
#include "pmm.h"
#include "version.h"

#define VERSION_FILE "/etc/version"     /* written last: with it, all the rest is there */

static const char* const folders[] = { "/bin", "/etc", "/tmp", FS_HOME };
#define FOLDERS (int)(sizeof folders / sizeof folders[0])

static const char welcome[] =
    "Welcome to AO OS!\r\n\r\n"
    "This folder is yours. The others in / belong to the system:\r\n"
    "  bin   programs: type a name to run one, like paint\r\n"
    "  dev   devices\r\n"
    "  etc   settings\r\n"
    "  proc  what is running\r\n"
    "  tmp   files that are gone after a restart\r\n"
    "  usb   a USB stick, while it is plugged in\r\n\r\n"
    "Try: ls /bin, cd /, edit test.txt, help\r\n";

static int ready;

/* What belongs in the version file: it changes with every change to a program. */
static uint32_t version_text(char* out) {
    uint32_t sum = 2166136261u;
    for (int i = 0; i < app_count; i++)
        for (uint32_t k = 0; k < apps[i].packed; k++) sum = (sum ^ apps[i].data[k]) * 16777619u;
    strcpy(out, "AO OS " KERNEL_VERSION_STRING "\nprograms ");
    char* p = out + strlen(out);
    for (int shift = 28; shift >= 0; shift -= 4) *p++ = "0123456789abcdef"[sum >> shift & 15];
    *p++ = '\n';
    return (uint32_t)(p - out);
}

static const char* app_path(int i, char path[64]) {
    strcpy(path, FS_BIN);
    strncpy(path + strlen(path), apps[i].name, 48);
    return path;
}

/* 0, or -1: no memory, or it cannot be written. */
static int write_app(int i, const char* path) {
    const app_t* a = &apps[i];
    uint64_t pages = (a->size + PAGE_SIZE - 1) / PAGE_SIZE;
    char* file = (char*)(uintptr_t)pmm_alloc_pages(pages);
    if (!file) return -1;
    memset(file, 0, a->size);
    for (uint32_t from = 0, to = 0; from < a->packed; ) {
        const unsigned char* p = a->data + from;
        uint32_t bytes = p[0] | (uint32_t)p[1] << 8, zeros = p[2] | (uint32_t)p[3] << 8;
        memcpy(file + to, p + 4, bytes);
        to += bytes + zeros;
        from += 4 + bytes;
    }
    int r = vfs_create(path, file, a->size);
    pmm_free_pages((uint64_t)(uintptr_t)file, pages);
    return r;
}

static volatile int written;

int fs_system_percent(void) { return app_count ? written * 100 / app_count : 100; }
void fs_system_restart(void) { written = 0; }

int fs_system_ready(void) { return ready; }

void system_files_init(void) {
    char want[64], have[64], path[64] = "";
    uint32_t len = version_text(want);
    ready = vfs_read_at(VERSION_FILE, 0, have, sizeof have) == (int)len && memcmp(want, have, len) == 0;
    if (ready) return;

    klog_info("Writing the system files...");
    int first = 0;
    for (int i = 0; i < FOLDERS; i++) first = vfs_mkdir(folders[i]) == 0;       /* fails if it is there; the last is the user's */
    ready = 1;
    for (int i = 0; i < app_count; i++, written = i)
        if (write_app(i, app_path(i, path)) != 0) ready = 0;
    if (first) vfs_create(FS_HOME "/welcome.txt", welcome, sizeof welcome - 1);
    if (!ready || vfs_create(VERSION_FILE, want, len) != 0) {
        ready = 0;
        klog_error("Could not write all system files (disk full?)");
    }
}

int fs_is_system(const char* name) {
    static char full[2 * FS_MAX_FILENAME];
    char path[64] = "";
    if (!name) return 0;
    fs_lock();
    int is = 0;
    if (vfs_full_path(full, sizeof full, name) == 0) {
        is = utf8_same(full, VERSION_FILE);
        for (int i = 0; i < FOLDERS; i++) is |= utf8_same(full, folders[i]);
        is |= fs_user() != 0 && strncmp(full, FS_BOOT "/", sizeof FS_BOOT) == 0;     /* FAT has no owners */
        for (int i = 0; i < app_count; i++) is |= utf8_same(full, app_path(i, path));
    }
    fs_unlock();
    return is;
}
