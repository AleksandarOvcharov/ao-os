/* The ext4 driver against the folder that an image was made from:
 *   ext4-host-test IMAGE same FOLDER     every file, folder and link is there, with the same bytes
 *   ext4-host-test IMAGE refused         it is not mounted
 *   ext4-host-test IMAGE damage N        N times with random damage: anything may fail, but nothing may crash or hang */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "block_cache.h"
#include "cp1251.h"
#include "disk.h"
#include "ext4.h"
#include "klog.h"
#include "partition.h"
#include "rtc.h"

static uint8_t* image;
static uint64_t sectors, reads;
static int checks;

#define CHECK(ok, what) do { checks++; if (!(ok)) { printf("FAIL line %d: %s\n", __LINE__, what); exit(1); } } while (0)

void disk_select(uint32_t disk) { (void)disk; }
uint32_t fs_user(void) { return 0; }
void klog_warn(const char* text) { (void)text; }
void klog_info(const char* text) { (void)text; }
void rtc_read(rtc_time_t* t) { memset(t, 0, sizeof *t); }
int disk_flush(void) { return 0; }
int block_cache_write_sector(uint32_t lba, const uint8_t* in) { (void)lba; (void)in; return -1; }        /* ext4_write_test.c does that */
int block_cache_read_sector(uint32_t lba, uint8_t* out) {
    reads++;
    if (lba >= sectors) return -1;
    memcpy(out, image + (uint64_t)lba * 512, 512);
    return 0;
}
int block_cache_read(uint32_t lba, uint32_t count, uint8_t* b) { for (; count; count--, lba++, b += 512) if (block_cache_read_sector(lba, b) != 0) return -1; return 0; }
int block_cache_write(uint32_t lba, uint32_t count, const uint8_t* b) { for (; count; count--, lba++, b += 512) if (block_cache_write_sector(lba, b) != 0) return -1; return 0; }

static const char* top;                         /* what / is in the image */
static char data[300000], want[sizeof data];

static void same_file(const char* path, const char* name, uint64_t size) {
    int fd = open(path, O_RDONLY);
    CHECK(fd >= 0, path);
    uint32_t length = 0;
    if (size <= sizeof data) {
        CHECK(ext4_read(name, data, &length, sizeof data) == 0 && length == size, path);
        CHECK(read(fd, want, sizeof want) == (ssize_t)size && memcmp(data, want, size) == 0, path);
    } else CHECK(ext4_read(name, data, &length, sizeof data) == -1 && length == size, path);
    for (uint64_t at = 0; at <= size; at += size / 97 + 1) {             /* pieces that are not whole blocks */
        ssize_t n = pread(fd, want, 5000, (off_t)at);
        CHECK(ext4_read_at(name, (uint32_t)at, data, 5000) == n && memcmp(data, want, (size_t)n) == 0, path);
    }
    CHECK(ext4_read_at(name, (uint32_t)size, data, 10) == 0, path);
    close(fd);
}

static void same_folder(const char* folder) {
    DIR* dir = opendir(folder);
    CHECK(dir, folder);
    int there = 0, count;
    char back[FS_MAX_FILENAME];
    strcpy(back, ext4_getcwd());
    for (struct dirent* e; (e = readdir(dir)); ) {
        char path[1000], name[600];
        struct stat s;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
        strcpy(name, e->d_name);
        CHECK(utf8_to_cp1251(name, (int)strlen(name) + 1, 1) > 0, path);
        there++;
        fs_file_info_t* files;
        int link = lstat(path, &s) == 0 && S_ISLNK(s.st_mode), at = 0;
        char to[500] = "", real[1000];
        if (link && readlink(path, to, sizeof to - 1) > 0 && to[0] == '/') snprintf(real, sizeof real, "%s%s", top, to);
        else strcpy(real, path);
        int broken = stat(real, &s) != 0;
        CHECK(ext4_list(&files, &count) == 0, path);
        while (at < count && strcmp(files[at].name, name) != 0) at++;
        CHECK(count == 512 || at < count, path);                        /* a longer folder is cut there */
        if (at < count) CHECK(files[at].is_directory == (!broken && S_ISDIR(s.st_mode)) && files[at].size == (broken || S_ISDIR(s.st_mode) ? 0 : s.st_size), path);
        if (broken) CHECK(ext4_read_at(name, 0, data, 1) == -1 && ext4_chdir(name) == -1, path);
        else if (S_ISREG(s.st_mode)) { same_file(path, name, (uint64_t)s.st_size); CHECK(ext4_chdir(name) == -1, path); }
        else {
            CHECK(ext4_read_at(name, 0, data, 1) == -1 && ext4_chdir(name) == 0, path);
            if (!link) { same_folder(path); CHECK(ext4_chdir("..") == 0, path); }
            CHECK(ext4_chdir(back) == 0 || !link || back[1], path);
            ext4_chdir("/");
            CHECK(!back[1] || ext4_chdir(back + 1) == 0, path);
        }
        CHECK(strcmp(ext4_getcwd(), back) == 0, path);
    }
    closedir(dir);
    fs_file_info_t* files;
    CHECK(ext4_list(&files, &count) == 0 && count == (there + (strcmp(back, "/") == 0) < 512 ? there + (strcmp(back, "/") == 0) : 512), folder);   /* and lost+found */
    CHECK(ext4_read_at("not there", 0, data, 1) == -1, folder);
}

static void wander(int depth) {
    fs_file_info_t* files;
    int count;
    char names[12][FS_MAX_FILENAME];
    if (ext4_list(&files, &count) != 0) return;
    int n = count < 12 ? count : 12;
    for (int i = 0; i < n; i++) strcpy(names[i], files[rand() % count].name);
    for (int i = 0; i < n; i++) {
        uint32_t size;
        ext4_read(names[i], data, &size, 20000);
        ext4_read_at(names[i], (uint32_t)rand(), data, 5000);
        if (depth && ext4_chdir(names[i]) == 0) { wander(depth - 1); ext4_chdir(".."); }
    }
}

int main(int argc, char** argv) {
    struct stat s;
    int fd = argc > 2 ? open(argv[1], O_RDONLY) : -1;
    if (fd < 0 || fstat(fd, &s) != 0) return 2;
    sectors = (uint64_t)s.st_size / 512;
    image = mmap(0, (size_t)s.st_size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    if (image == MAP_FAILED) return 2;
    int mounted = ext4_mount(1, 1, 0, PARTITION_NONE) == 0;
    if (!strcmp(argv[2], "refused")) CHECK(!mounted, "mounted");
    else if (!strcmp(argv[2], "same")) {
        uint32_t total, used, left;
        CHECK(mounted, "not mounted");
        ext4_get_disk_info(&total, &used, &left);
        CHECK(total == (uint64_t)s.st_size / 1024 && used && left && used + left == total, "sizes");
        top = argv[3];
        same_folder(top);
        CHECK(ext4_mount(1, 1, 0, 0x0C) == -1, "a FAT partition");
    } else {
        /* Where there is anything at all: the empty parts are not worth damaging */
        static uint32_t blocks[1000000];
        int used = 0, opened = 0;
        uint64_t most = 0;
        for (uint32_t b = 1; b < sectors && used < 1000000; b++) {
            const uint8_t* p = image + (uint64_t)b * 512;
            if (p[0] || memcmp(p, p + 1, 511) != 0) blocks[used++] = b;
        }
        for (int i = 0; i < atoi(argv[3]); i++) {
            struct { uint64_t at; uint8_t was; } undo[400];
            srand((unsigned)i);
            int n = 1 + rand() % 400;
            for (int k = 0; k < n; k++) {
                uint32_t b = k % 8 ? blocks[rand() % (used < 400 ? used : 400)] : blocks[rand() % used];       /* the first ones say where all else is */
                if (b == 2 && i % 4) b = blocks[rand() % used];         /* not the superblock every time */
                undo[k].at = (uint64_t)b * 512 + (uint64_t)(rand() % 512);
                undo[k].was = image[undo[k].at];
                image[undo[k].at] = rand() % 3 ? (uint8_t)rand() : 0xFF;
            }
            reads = 0;
            if (ext4_mount(1, 1, 0, PARTITION_NONE) == 0) { opened++; wander(2); }
            if (reads > most) most = reads;
            while (n--) image[undo[n].at] = undo[n].was;
        }
        checks = opened;
        CHECK(opened > 0, "none could be mounted, so nothing was tested");
        printf("     at most %llu sectors read in one round\n", (unsigned long long)most);
    }
    printf("PASS %s %s (%d checks)\n", argv[1], argv[2], checks);
    return 0;
}
