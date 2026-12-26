/* Writing with the ext4 driver:
 *   ext4-write-test IMAGE all           makes, changes, renames and deletes, and compares with what it knows; IMAGE is changed
 *   ext4-write-test IMAGE full          until there is no room, and then again
 *   ext4-write-test IMAGE power PART OF         cuts the power after every single write of each kind of change. After it, the driver
 *                                       must find the old contents or the new, and e2fsck nothing wrong. PART of OF of the cuts.
 *   ext4-write-test IMAGE show NAME...  reads these files, after what is in the journal; IMAGE is changed
 *   ext4-write-test IMAGE format        makes a volume of the size of IMAGE in it
 *   ext4-write-test IMAGE users         who may read and write what; IMAGE is changed
 *   ext4-write-test IMAGE damage N      N rounds with random damage: anything may fail, but nothing may crash or hang */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "block_cache.h"
#include "disk.h"
#include "ext4.h"
#include "klog.h"
#include "partition.h"
#include "rtc.h"

#define CHECK(ok) do { checks++; if (!(ok)) { printf("FAIL line %d: %s (%s)\n", __LINE__, #ok, now_doing); exit(1); } } while (0)

static const char* now_doing = "";
static uint8_t* image;
static const char* image_path;
static uint64_t sectors;
static int checks;

/* What was written since start_log(), in order; flushed: how many of them were surely on the disk at that time */
typedef struct { uint32_t lba, flushed; uint8_t old[512], new[512]; } write_t;
static write_t* writes;
static uint32_t write_count, flushed;
static int logging;

void disk_select(uint32_t disk) { (void)disk; }
int disk_flush(void) { flushed = write_count; return 0; }
void klog_warn(const char* text) { (void)text; }
void klog_info(const char* text) { (void)text; }
void rtc_read(rtc_time_t* t) { *t = (rtc_time_t){ 1, 2, 3, 25, 12, 2026, 5 }; }
int block_cache_read_sector(uint32_t lba, uint8_t* out) {
    if (lba >= sectors) return -1;
    memcpy(out, image + (uint64_t)lba * 512, 512);
    return 0;
}
int block_cache_write_sector(uint32_t lba, const uint8_t* in) {
    if (lba >= sectors) return -1;
    if (logging) {
        if (write_count == 60000) { printf("FAIL too many writes\n"); exit(1); }
        write_t* w = &writes[write_count++];
        w->lba = lba; w->flushed = flushed;
        memcpy(w->old, image + (uint64_t)lba * 512, 512);
        memcpy(w->new, in, 512);
    }
    memcpy(image + (uint64_t)lba * 512, in, 512);
    return 0;
}
int block_cache_read(uint32_t lba, uint32_t count, uint8_t* b) { for (; count; count--, lba++, b += 512) if (block_cache_read_sector(lba, b) != 0) return -1; return 0; }
int block_cache_write(uint32_t lba, uint32_t count, const uint8_t* b) { for (; count; count--, lba++, b += 512) if (block_cache_write_sector(lba, b) != 0) return -1; return 0; }

static uint32_t me;
uint32_t fs_user(void) { return me; }

static int mount(void) { return ext4_mount(1, 1, 0, PARTITION_NONE); }
static int writable(void) { return strcmp(ext4_name(), "ext4") == 0; }

static char big[3000000], got[sizeof big];
static void pattern(int seed) { uint32_t x = (uint32_t)seed * 2654435761u + 1; for (size_t i = 0; i < sizeof big; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; big[i] = (char)x; } }

static int has(const char* name, const char* data, uint32_t size) {
    uint32_t n = 0;
    return ext4_read(name, got, &n, sizeof got) == 0 && n == size && memcmp(got, data, size) == 0;
}
static int there(const char* name) { char c; return ext4_read_at(name, 0, &c, 1) >= 0; }

static uint32_t free_kb(void) { uint32_t total, used, left; ext4_get_disk_info(&total, &used, &left); return left; }

/* e2fsck must find nothing to mend. replay: let it use the journal itself first. */
static int sound(int replay) {
    char command[600];
    if (replay) {
        snprintf(command, sizeof command, "e2fsck -fy %s > %s.log 2>&1", image_path, image_path);
        int r = system(command);
        if (WEXITSTATUS(r) > 1) return 0;
        snprintf(command, sizeof command, "! grep -v 'recovering journal\\|orphan\\|Clearing\\|Freeing' %s.log | grep -qi 'fix\\|wrong\\|error\\|corrupt\\|invalid'", image_path);
        if (system(command) != 0) return 0;
    }
    snprintf(command, sizeof command, "e2fsck -fn %s > %s.log 2>&1", image_path, image_path);
    return system(command) == 0;
}

static void all(void) {
    CHECK(mount() == 0 && writable());
    uint32_t at_first = free_kb();
    now_doing = "files";
    pattern(1);
    CHECK(ext4_create("empty", "", 0) == 0 && has("empty", "", 0));
    CHECK(ext4_create("small", "hello", 5) == 0 && has("small", "hello", 5));
    CHECK(ext4_create("large", big, sizeof big) == 0 && has("large", big, sizeof big));
    CHECK(sound(0));
    CHECK(ext4_create("large", "now small", 9) == 0 && has("large", "now small", 9));
    CHECK(ext4_create("small", big, 700000) == 0 && has("small", big, 700000));
    now_doing = "pieces";
    uint32_t size = 0;
    for (int i = 0; size < 900000; i++) {                               /* two files that grow in turn, so both are in many pieces */
        uint32_t n = (uint32_t)(i * 37 % 5000 + 1);
        CHECK(ext4_write_at("large", size ? size : 0, big + size, n) == 0 || size == 0);
        CHECK(ext4_write_at("empty", size, big + size, n) == 0);
        size += n;
    }
    CHECK(has("large", big, size) && has("empty", big, size));
    CHECK(ext4_write_at("empty", 12345, "in the middle", 13) == 0);
    memcpy(got, "", 0);
    CHECK(ext4_read_at("empty", 12345, got, 13) == 13 && memcmp(got, "in the middle", 13) == 0);
    CHECK(ext4_write_at("empty", size - 3, "over the end", 12) == 0 && ext4_read_at("empty", size - 3, got, 100) == 12 && memcmp(got, "over the end", 12) == 0);
    CHECK(ext4_write_at("empty", size + 1000, "x", 1) == -1);           /* no holes */
    CHECK(sound(0));
    now_doing = "folders";
    CHECK(ext4_mkdir("folder") == 0 && ext4_mkdir("folder") == -1 && ext4_chdir("folder") == 0);
    char name[300];
    for (int i = 0; i < 400; i++) { snprintf(name, sizeof name, "a file with quite a long name, number %d", i); CHECK(ext4_create(name, name, (uint32_t)strlen(name)) == 0); }
    for (int i = 0; i < 400; i += 3) { snprintf(name, sizeof name, "a file with quite a long name, number %d", i); CHECK(ext4_delete(name) == 0 && !there(name) && ext4_delete(name) == -1); }
    for (int i = 0; i < 400; i++) { snprintf(name, sizeof name, "a file with quite a long name, number %d", i); CHECK(i % 3 ? has(name, name, (uint32_t)strlen(name)) : !there(name)); }
    memset(name, 'n', 255); name[255] = 0;
    CHECK(ext4_create(name, "longest", 7) == 0 && has(name, "longest", 7));
    for (int i = 0; i < 128; i++) memcpy(name + 2 * i, "я", 2);          /* 256 bytes */
    name[256] = 0;
    CHECK(ext4_create(name, "", 0) == -1);
    CHECK(ext4_create("Здравей", "cyrillic", 8) == 0 && has("Здравей", "cyrillic", 8) && !there("здравей"));
    CHECK(ext4_create("\xC7\xE4", "", 0) == -1 && ext4_create("a\xC0\xAF" "b", "", 0) == -1 && ext4_create("a\x01", "", 0) == -1);
    CHECK(ext4_create("a/b", "", 0) == -1 && ext4_create("..", "", 0) == -1 && ext4_create("", "", 0) == -1 && ext4_mkdir("..") == -1);
    CHECK(ext4_mkdir("inner") == 0 && ext4_chdir("inner") == 0 && ext4_create("deep", "deep", 4) == 0 && ext4_chdir("..") == 0);
    CHECK(ext4_rmdir("inner") == -1 && ext4_delete("inner") == -1 && ext4_create("inner", "", 0) == -1);
    CHECK(ext4_rename("inner", "renamed") == 0 && ext4_chdir("inner") == -1 && ext4_chdir("renamed") == 0 && has("deep", "deep", 4));
    CHECK(ext4_delete("deep") == 0 && ext4_chdir("..") == 0 && ext4_rmdir("renamed") == 0 && ext4_rmdir("renamed") == -1);
    ext4_chdir("/");
    CHECK(ext4_rename("small", "large") == -1 && ext4_rename("small", "SMALL") == 0 && !there("small") && has("SMALL", big, 700000));
    CHECK(sound(0));
    now_doing = "what Linux made";                                      /* from test-ext4.sh */
    if (there("many/file number 5 with quite a long name")) {
        CHECK(ext4_create("hello.txt", "changed", 7) == 0 && has("short link", "changed", 7));
        CHECK(ext4_create("short link", "through a link", 14) == 0 && has("hello.txt", "through a link", 14));
        CHECK(ext4_delete("short link") == 0 && has("hello.txt", "through a link", 14) && ext4_delete("long link") == 0 && ext4_delete("broken") == 0);
        CHECK(ext4_write_at("holes", 8192, "x", 1) == -1 && ext4_delete("holes") == 0 && ext4_delete("large.bin") == 0);
        CHECK(ext4_chdir("many") == 0 && ext4_delete("file number 5 with quite a long name") == 0 && sound(0));          /* it has an index */
        CHECK(ext4_create("new", "new", 3) == 0 && has("new", "new", 3) && there("file number 699 with quite a long name") && sound(0));
        for (int i = 0; i < 700; i++) { snprintf(name, sizeof name, "file number %d with quite a long name", i); CHECK(ext4_delete(name) == (i == 5 ? -1 : 0)); }
        CHECK(ext4_delete("new") == 0 && ext4_chdir("..") == 0 && ext4_rmdir("many") == 0);
    } else {
        now_doing = "all given back";
        CHECK(ext4_delete("large") == 0 && ext4_delete("empty") == 0 && ext4_delete("SMALL") == 0 && ext4_chdir("folder") == 0);
        fs_file_info_t* files; int count;
        while (ext4_list(&files, &count) == 0 && count) { strcpy(name, files[0].name); CHECK(ext4_delete(name) == 0); }
        CHECK(ext4_chdir("..") == 0 && ext4_rmdir("folder") == 0);
        CHECK(free_kb() == at_first);
    }
    CHECK(sound(0));
}

static void full(void) {
    CHECK(mount() == 0 && writable());
    pattern(2);
    uint32_t before = free_kb();
    for (int round = 0; round < 2; round++) {
        char name[30];
        int n = 0;
        do snprintf(name, sizeof name, "file %d", n); while (ext4_create(name, big, 400000) == 0 && ++n);
        CHECK(n > 5 && !there(name) && writable());
        CHECK(ext4_create("file 0", big + 1, 700000) == -1 && has("file 0", big, 400000));
        uint32_t size = 0;
        CHECK(ext4_create("last", "", 0) == 0);
        while (ext4_write_at("last", size, big + size, 3000) == 0) size += 3000;
        CHECK(free_kb() < 20 && has("last", big, size) && sound(0));
        CHECK(ext4_delete("last") == 0);
        while (n--) { snprintf(name, sizeof name, "file %d", n); CHECK(ext4_delete(name) == 0); }
        CHECK(free_kb() == before && sound(0));
    }
}

/* The changes that the power is cut in. Each leaves "x" and "d" for the next one. */
static uint32_t x_size;
static int step(int i) {
    switch (i) {
        case 0: x_size = 3000; return ext4_create("x", big, x_size);                    /* new */
        case 1: x_size = 200000; return ext4_create("x", big + 7, x_size);              /* larger than one change */
        case 2: return ext4_write_at("x", 200000, big + 200007, 100000);
        case 3: return ext4_rename("x", "y");
        case 4: return ext4_mkdir("d");
        case 5: x_size = 10; return ext4_create("y", big + 9, x_size);                  /* the old contents are given back */
        case 6: return ext4_write_at("x2", 500, big, 9000);
        case 7: return ext4_delete("x2");
        case 8: return ext4_rmdir("d");
        case 9: return ext4_create("a name so long that this folder needs one more block than it had before, or at least it is likely", "", 0);
    }
    return -2;
}
#define STEPS 10

/* What a program would see: 1 if step i has not happened, 2 if it has, 0 if it is neither. 3: some of it, where that is allowed. */
static int state(int i) {
    uint32_t n;
    switch (i) {
        case 0: return !there("x") ? 1 : has("x", big, 3000) ? 2 : 0;
        case 1: return has("x", big, 3000) ? 1 : has("x", big + 7, 200000) ? 2 : 0;
        case 2: return ext4_read("x", got, &n, sizeof got) == 0 && n >= 200000 && n <= 300000 && memcmp(got, big + 7, n) == 0 ? (n == 200000 ? 1 : n == 300000 ? 2 : 3) : 0;
        case 3: return there("x") + there("y") != 1 ? 0 : has("x", big + 7, 300000) ? 1 : has("y", big + 7, 300000) ? 2 : 0;
        case 4: { int r = ext4_chdir("d") == 0; ext4_chdir("/"); return r ? 2 : 1; }
        case 5: return has("y", big + 7, 300000) ? 1 : has("y", big + 9, 10) ? 2 : 0;
        case 6: return ext4_read("x2", got, &n, sizeof got) == 0 && (n == 500 || n == 9500) ? (n == 500 ? 1 : memcmp(got + 500, big, 9000) == 0 ? 2 : 0) : 0;
        case 7: return there("x2") ? 1 : 2;
        case 8: { int r = ext4_chdir("d") == 0; ext4_chdir("/"); return r ? 1 : 2; }
        case 9: return there("a name so long that this folder needs one more block than it had before, or at least it is likely") ? 2 : 1;
    }
    return 0;
}

static void power(int part, int of) {
    int cuts = 0, before = 0;
    writes = malloc(60000 * sizeof *writes);
    uint8_t* saved = malloc(sectors * 512);
    CHECK(mount() == 0 && writable());
    pattern(3);
    CHECK(ext4_create("x2", "", 0) == 0 && ext4_write_at("x2", 0, big + 100, 500) == 0);
    for (int i = 0; i < STEPS; i++) {
        char what[60];
        snprintf(what, sizeof what, "change %d", i);
        now_doing = what;
        write_count = flushed = 0;
        logging = 1;
        CHECK(step(i) == 0);
        logging = 0;
        CHECK(state(i) == 2);
        uint32_t total = write_count;
        memcpy(saved, image, sectors * 512);
        /* All cuts of a small change; of a large one, whose middle is data only, those near a flush and some others */
        for (uint32_t cut = 0; cut <= total; cut++) {
            int near = total < 150 || cut % 23 == 0;
            for (uint32_t k = cut > 2 ? cut - 2 : 0; k < cut + 2 && k < total; k++) near |= k && writes[k].flushed != writes[k - 1].flushed;
            if (!near || ++before % of != part) continue;
            for (int kind = 0; kind < 4; kind++) {      /* 0, 1: in order; 2, 3: the disk had put off some since the last flush */
                snprintf(what, sizeof what, "change %d, cut %u of %u, kind %d", i, cut, total, kind);
                memcpy(image, saved, sectors * 512);
                for (uint32_t k = total; k-- > 0; ) memcpy(image + (uint64_t)writes[k].lba * 512, writes[k].old, 512);
                uint32_t sure = cut < total ? writes[cut].flushed : total;
                for (uint32_t k = 0; k < cut; k++)
                    if (kind < 2 || k < sure || rand() % 2) memcpy(image + (uint64_t)writes[k].lba * 512, writes[k].new, 512);
                cuts++;
                if (kind % 2) CHECK(sound(1));          /* Linux finishes it, */
                CHECK(mount() == 0 && writable());      /* or AO OS */
                int s = state(i);
                CHECK(s == 1 || s == 2 || (s == 3 && i == 2));
                CHECK(sound(0));
                CHECK(ext4_create("after", "goes on", 7) == 0 && ext4_delete("after") == 0);
            }
        }
        memcpy(image, saved, sectors * 512);
        CHECK(mount() == 0);
    }
    CHECK(cuts > 100 / of);
    free(saved); free(writes);
    printf("     %d power cuts\n", cuts);
}

static void damage(int rounds) {
    static struct { uint32_t lba; uint8_t old[512]; } undo[200];
    writes = malloc(60000 * sizeof *writes);
    pattern(4);
    static uint32_t used[400000];
    int n = 0, worked = 0;
    for (uint32_t b = 2; b < sectors && n < 400000; b++) { const uint8_t* p = image + (uint64_t)b * 512; if (p[0] || memcmp(p, p + 1, 511) != 0) used[n++] = b; }
    for (int i = 0; i < rounds; i++) {
        srand((unsigned)i);
        int k = 1 + rand() % 200;
        for (int j = 0; j < k; j++) {
            undo[j].lba = used[rand() % (j % 4 && n > 300 ? 300 : n)];
            uint8_t* p = image + (uint64_t)undo[j].lba * 512;
            memcpy(undo[j].old, p, 512);
            for (int m = rand() % 3 + 1; m--; ) p[rand() % 512] = rand() % 3 ? (uint8_t)rand() : 0xFF;
        }
        if (i % 2) { uint32_t f; memcpy(&f, image + 1024 + 96, 4); f |= 4; memcpy(image + 1024 + 96, &f, 4); }          /* and something in the journal, perhaps */
        write_count = flushed = 0;
        logging = 1;
        if (mount() == 0) {
            ext4_chdir(i % 3 ? "/" : "many");
            worked += ext4_create("new", big, 100000) == 0;
            ext4_write_at("new", 5000, big, 100000);
            ext4_write_at("hello.txt", 3, big, 9000);
            ext4_create("hello.txt", big, 10);
            ext4_mkdir("dir"); ext4_rename("dir", "dir2"); ext4_rmdir("dir2");
            ext4_delete("large.bin"); ext4_delete("holes"); ext4_delete("new"); ext4_delete("file number 9 with quite a long name");
        }
        logging = 0;
        while (write_count--) memcpy(image + (uint64_t)writes[write_count].lba * 512, writes[write_count].old, 512);
        if (i % 2) { uint32_t f; memcpy(&f, image + 1024 + 96, 4); f &= ~4u; memcpy(image + 1024 + 96, &f, 4); }
        while (k--) memcpy(image + (uint64_t)undo[k].lba * 512, undo[k].old, 512);
    }
    checks = worked;
    printf("     a file was written in %d rounds of %d\n", worked, rounds);
}

/* Who may do what on AO OS's own volume. */
static void users(void) {
    fs_access_t a;
    CHECK(ext4_mount(0, 1, 0, PARTITION_NONE) == 0 && writable());
    CHECK(ext4_create("secret", "s", 1) == 0 && ext4_set_access("secret", &(fs_access_t){ 0, 0600 }) == 0 && ext4_create("open", "o", 1) == 0);
    CHECK(ext4_mkdir("ana") == 0 && ext4_set_access("ana", &(fs_access_t){ 70000, 0700 }) == 0);
    CHECK(ext4_mkdir("drop") == 0 && ext4_set_access("drop", &(fs_access_t){ 0, 0733 }) == 0);
    me = 70000;                                                         /* more than 16 bits */
    now_doing = "what is the system's";
    CHECK(has("open", "o", 1) && !there("secret") && ext4_get_access("secret", &a) == 0 && a.user == 0 && a.mode == 0600);
    CHECK(ext4_create("open", "x", 1) != 0 && ext4_write_at("open", 0, "x", 1) != 0 && ext4_create("new", "x", 1) != 0 && ext4_mkdir("new") != 0);
    CHECK(ext4_delete("open") != 0 && ext4_rename("open", "mine") != 0 && ext4_rmdir("drop") != 0);
    CHECK(ext4_set_access("open", &(fs_access_t){ 0, 0777 }) != 0 && ext4_set_access("open", &(fs_access_t){ 70000, 0644 }) != 0);
    now_doing = "what is ana's";
    CHECK(ext4_chdir("ana") == 0 && ext4_create("note", "mine", 4) == 0 && ext4_get_access("note", &a) == 0 && a.user == 70000 && a.mode == 0644);
    CHECK(ext4_mkdir("sub") == 0 && ext4_rename("note", "note2") == 0 && ext4_write_at("note2", 4, "!", 1) == 0 && has("note2", "mine!", 5));
    CHECK(ext4_set_access("note2", &(fs_access_t){ 0, 0644 }) != 0 && ext4_set_access("note2", &(fs_access_t){ 70000, 0 }) == 0 && !there("note2"));
    CHECK(ext4_set_access("note2", &(fs_access_t){ 70000, 0400 }) == 0 && has("note2", "mine!", 5) && ext4_write_at("note2", 0, "x", 1) != 0 && ext4_create("note2", "", 0) != 0);
    CHECK(ext4_chdir("/") == 0);
    now_doing = "what others may";
    me = 1001;
    fs_file_info_t* list; int n;
    CHECK(ext4_chdir("ana") != 0 && !there("ana/note2") && ext4_get_access("ana/note2", &a) != 0);
    CHECK(ext4_chdir("drop") == 0 && ext4_list(&list, &n) != 0 && ext4_create("given", "g", 1) == 0 && has("given", "g", 1) && ext4_chdir("/") == 0);
    now_doing = "what the system may";
    me = 0;
    CHECK(has("ana/note2", "mine!", 5) && ext4_create("ana/note2", "root was here", 13) == 0 && ext4_get_access("ana/note2", &a) == 0 && a.user == 70000 && a.mode == 0400);
    CHECK(ext4_get_access("drop/given", &a) == 0 && a.user == 1001 && ext4_set_access("drop/given", &(fs_access_t){ 70000, 0644 }) == 0);
    CHECK(sound(0));
    now_doing = "a disk on USB";                                        /* is open to whoever sits there */
    CHECK(mount() == 0);
    me = 1001;
    CHECK(has("secret", "s", 1) && ext4_create("ana/more", "m", 1) != 0 && ext4_chdir("ana") == 0 && ext4_create("more", "m", 1) == 0 && ext4_get_access("more", &a) == 0 && a.user == 70000);
    me = 0;
    CHECK(sound(0));
}

int main(int argc, char** argv) {
    struct stat s;
    int fd = argc > 2 ? open(image_path = argv[1], O_RDWR) : -1;
    if (fd < 0 || fstat(fd, &s) != 0) return 2;
    sectors = (uint64_t)s.st_size / 512;
    image = mmap(0, (size_t)s.st_size, PROT_READ | PROT_WRITE, !strcmp(argv[2], "damage") ? MAP_PRIVATE : MAP_SHARED, fd, 0);
    if (image == MAP_FAILED) return 2;
    if (!strcmp(argv[2], "all")) all();
    else if (!strcmp(argv[2], "format")) {
        uint8_t id[16] = "a random number";
        id[6] = 0x4F; id[8] = 0x80;
        CHECK(ext4_format(1, 0, (uint32_t)sectors, id) == 0 && mount() == 0 && writable() && sound(0));
    }
    else if (!strcmp(argv[2], "full")) full();
    else if (!strcmp(argv[2], "users")) users();
    else if (!strcmp(argv[2], "power")) power(atoi(argv[3]), atoi(argv[4]));
    else if (!strcmp(argv[2], "damage")) damage(atoi(argv[3]));
    else {
        CHECK(mount() == 0);
        printf("%s\n", ext4_name());
        for (int i = 3; i < argc; i++) { uint32_t n = 0; int r = ext4_read(argv[i], got, &n, 200); printf("%s: %.*s\n", argv[i], r ? 1 : (int)n, r ? "-" : got); }
        return 0;
    }
    printf("PASS %s %s (%d checks)\n", argv[1], argv[2], checks);
    return 0;
}
