/* fsck-ao - read-only FAT12/FAT16/FAT32 consistency checker (host tool).
 *
 *   fsck-ao [-v] [-o FIRST_SECTOR] IMAGE        exit 0 = clean, 1 = inconsistencies found, 2 = usage/IO
 *
 * Checks, in the spirit of `fsck.fat -n`:
 *   - boot sector fields, signature, and that the cluster count matches the type
 *   - every FAT copy identical; FAT[0] carries the media byte, FAT[1] is end-of-chain
 *   - walks the whole directory tree: "." / ".." entries, cluster chains that stay
 *     in range, never hit a free/bad cluster, never loop, never share clusters,
 *     and whose length matches the recorded file size
 *   - clusters that are allocated in the FAT but reachable from no file ("lost")
 *   - FAT32: FSInfo signatures and free-cluster count, backup boot sector copy
 *
 * It never writes to the image. */
#include "hostio.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#define SS 512u

static FILE* img;
static int verbose, errors;

static int type;
static uint32_t total, reserved, nfats, fat_sectors, root_entries, root_sectors;
static uint32_t spc, clusters, first_data, root_cluster, max_cluster;
static uint8_t media;
static uint32_t* fat;       /* first FAT copy, one entry per cluster number */
static uint8_t* owned;      /* cluster reachable from the tree */

static void err(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void err(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    fputs("fsck-ao: ", stderr); vfprintf(stderr, fmt, ap); fputc('\n', stderr);
    va_end(ap);
    errors++;
}

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static uint32_t volume_at;  /* of a partition: its first sector */

static int read_sector(uint32_t lba, uint8_t* buf) {
    if (host_seek(img, ((int64_t)volume_at + lba) * SS, SEEK_SET) != 0 || fread(buf, 1, SS, img) != SS) return -1;
    return 0;
}

static uint32_t fat_get_raw(const uint8_t* f, uint32_t n) {
    if (type == 12) {
        uint32_t o = n + n / 2;
        uint32_t v = f[o] | ((uint32_t)f[o + 1] << 8);
        return (n & 1) ? v >> 4 : v & 0x0FFF;
    }
    if (type == 16) return rd16(f + n * 2);
    return rd32(f + n * 4) & 0x0FFFFFFF;
}

static int is_eoc(uint32_t v) { return type == 12 ? v >= 0xFF8 : (type == 16 ? v >= 0xFFF8 : v >= 0x0FFFFFF8); }
static int is_bad(uint32_t v) { return type == 12 ? v == 0xFF7 : (type == 16 ? v == 0xFFF7 : v == 0x0FFFFFF7); }
static uint32_t cluster_lba(uint32_t c) { return first_data + (c - 2) * spc; }

/* Follows one chain, claiming clusters. Returns its length (0 if unusable). */
static uint32_t walk_chain(uint32_t first, const char* path, uint32_t* last_out) {
    uint32_t c = first, count = 0, last = 0;
    for (;;) {
        if (c < 2 || c > max_cluster) { err("%s: cluster %u out of range", path, c); return count; }
        if (owned[c]) { err("%s: cluster %u is cross-linked or the chain loops", path, c); return count; }
        owned[c] = 1;
        count++;
        last = c;
        uint32_t next = fat[c];
        if (next == 0) { err("%s: chain runs into free cluster after %u", path, c); break; }
        if (is_bad(next)) { err("%s: chain contains a bad cluster after %u", path, c); break; }
        if (is_eoc(next)) break;
        c = next;
    }
    if (last_out) *last_out = last;
    return count;
}

static void scan_dir(uint32_t first_cluster, const char* path, uint32_t parent, int depth);

static void check_entry(const uint8_t* e, const char* dirpath, uint32_t dir_cluster, uint32_t parent, int depth, int* stop) {
    if (e[0] == 0x00) { *stop = 1; return; }
    if (e[0] == 0xE5) return;
    uint8_t attr = e[11];
    if (attr == 0x0F) return;                       /* long file name fragment */
    if (attr & 0x08) return;                        /* volume label */

    char name[13]; int n = 0;
    for (int i = 0; i < 8 && e[i] != ' '; i++) name[n++] = (char)e[i];
    if (e[8] != ' ') { name[n++] = '.'; for (int i = 8; i < 11 && e[i] != ' '; i++) name[n++] = (char)e[i]; }
    name[n] = '\0';
    char path[512];
    snprintf(path, sizeof(path), "%s%s%s", dirpath, dirpath[strlen(dirpath) - 1] == '/' ? "" : "/", name);

    uint32_t first = rd16(e + 26) | (type == 32 ? (uint32_t)rd16(e + 20) << 16 : 0);
    uint32_t size = rd32(e + 28);
    int is_dir = (attr & 0x10) != 0;

    if (is_dir && (!strcmp(name, ".") || !strcmp(name, ".."))) {
        uint32_t want = name[1] == '.' ? parent : dir_cluster;
        if (first != want) err("%s: %s entry points to cluster %u, expected %u", dirpath, name, first, want);
        return;
    }
    if (!is_dir && size == 0) {
        if (first != 0) err("%s: empty file has cluster %u allocated", path, first);
        return;
    }
    if (first == 0) { err("%s: has size %u/dir flag but no first cluster", path, size); return; }

    uint32_t last = 0;
    uint32_t len = walk_chain(first, path, &last);
    if (!is_dir) {
        uint32_t cbytes = spc * SS;
        uint32_t want = (uint32_t)(((uint64_t)size + cbytes - 1) / cbytes);
        if (len != want) err("%s: file size %u needs %u clusters but chain has %u", path, size, want, len);
    } else if (size != 0) {
        err("%s: directory has non-zero size %u", path, size);
    }
    /* ".." of a directory directly under the root is stored as 0, even on FAT32. */
    uint32_t child_parent = (type == 32 && dir_cluster == root_cluster) ? 0 : dir_cluster;
    if (is_dir && len > 0 && depth < 64) scan_dir(first, path, child_parent, depth + 1);
    else if (is_dir && depth >= 64) err("%s: directories nested too deeply", path);
}

static void scan_dir(uint32_t first_cluster, const char* path, uint32_t parent, int depth) {
    uint8_t sec[SS];
    int stop = 0;
    if (first_cluster == 0) {                       /* FAT12/16 fixed root */
        uint32_t lba = reserved + nfats * fat_sectors;
        for (uint32_t s = 0; s < root_sectors && !stop; s++) {
            if (read_sector(lba + s, sec) != 0) { err("cannot read root directory"); return; }
            for (int o = 0; o < (int)SS && !stop; o += 32) check_entry(sec + o, path, 0, 0, depth, &stop);
        }
        return;
    }
    uint32_t c = first_cluster, guard = 0;
    while (c >= 2 && c <= max_cluster && !stop && guard++ <= max_cluster) {
        for (uint32_t s = 0; s < spc && !stop; s++) {
            if (read_sector(cluster_lba(c) + s, sec) != 0) { err("%s: cannot read cluster %u", path, c); return; }
            for (int o = 0; o < (int)SS && !stop; o += 32) check_entry(sec + o, path, first_cluster, parent, depth, &stop);
        }
        uint32_t next = fat[c];
        if (is_eoc(next) || next == 0 || is_bad(next)) break;
        c = next;
    }
}

int main(int argc, char** argv) {
    const char* path = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "-n") || !strcmp(argv[i], "-r")) { /* accepted for fsck.fat compatibility */ }
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) volume_at = (uint32_t)strtoul(argv[++i], 0, 10);
        else path = argv[i];
    }
    if (!path) { fprintf(stderr, "usage: fsck-ao [-v] [-o FIRST_SECTOR] IMAGE\n"); return 2; }
    img = fopen(path, "rb");
    if (!img) { perror(path); return 2; }
    if (host_seek(img, 0, SEEK_END) != 0) { fprintf(stderr, "fsck-ao: cannot size image\n"); return 2; }
    uint64_t file_sectors = (uint64_t)host_tell(img) / SS - volume_at;

    uint8_t boot[SS];
    if (read_sector(0, boot) != 0) { fprintf(stderr, "fsck-ao: cannot read boot sector\n"); return 2; }
    if (boot[510] != 0x55 || boot[511] != 0xAA) { err("boot sector signature missing"); return 1; }
    if (rd16(boot + 11) != SS) { err("unsupported sector size %u", rd16(boot + 11)); return 1; }
    spc = boot[13];
    reserved = rd16(boot + 14);
    nfats = boot[16];
    root_entries = rd16(boot + 17);
    total = rd16(boot + 19) ? rd16(boot + 19) : rd32(boot + 32);
    media = boot[21];
    fat_sectors = rd16(boot + 22) ? rd16(boot + 22) : rd32(boot + 36);
    if (!spc || (spc & (spc - 1)) || spc > 128) { err("invalid sectors per cluster %u", spc); return 1; }
    if (!reserved || !nfats || !fat_sectors || !total) { err("zero in a required BPB field"); return 1; }
    if (total > file_sectors) err("volume claims %u sectors but the image only has %lu", total, (unsigned long)file_sectors);

    root_sectors = (root_entries * 32 + SS - 1) / SS;
    first_data = reserved + nfats * fat_sectors + root_sectors;
    if (first_data >= total) { err("FATs and root directory do not fit in the volume"); return 1; }
    clusters = (total - first_data) / spc;
    type = clusters < 4085 ? 12 : (clusters < 65525 ? 16 : 32);
    max_cluster = clusters + 1;
    root_cluster = type == 32 ? (rd32(boot + 44) & 0x0FFFFFFF) : 0;
    if (type == 32 && root_entries) err("FAT32 volume has a fixed root directory");
    if (type != 32 && !root_entries) err("FAT%d volume has no root directory entries", type);
    if (type == 32 && (root_cluster < 2 || root_cluster > max_cluster)) { err("bad root cluster %u", root_cluster); return 1; }
    {   /* The FAT must be large enough for every cluster. */
        uint64_t need = type == 12 ? ((uint64_t)(clusters + 2) * 3 + 1) / 2 : (uint64_t)(clusters + 2) * (type == 16 ? 2 : 4);
        if ((uint64_t)fat_sectors * SS < need) { err("FAT is too small for %u clusters", clusters); return 1; }
    }

    /* Load and compare the FAT copies. */
    uint8_t* f0 = (uint8_t*)malloc((size_t)fat_sectors * SS);
    uint8_t* fx = (uint8_t*)malloc((size_t)fat_sectors * SS);
    fat = (uint32_t*)calloc(max_cluster + 2, sizeof(uint32_t));
    owned = (uint8_t*)calloc(max_cluster + 2, 1);
    if (!f0 || !fx || !fat || !owned) { fprintf(stderr, "fsck-ao: out of memory\n"); return 2; }
    for (uint32_t s = 0; s < fat_sectors; s++)
        if (read_sector(reserved + s, f0 + (size_t)s * SS) != 0) { err("cannot read FAT"); return 1; }
    for (uint32_t c = 1; c < nfats; c++) {
        for (uint32_t s = 0; s < fat_sectors; s++)
            if (read_sector(reserved + c * fat_sectors + s, fx + (size_t)s * SS) != 0) { err("cannot read FAT %u", c + 1); return 1; }
        if (memcmp(f0, fx, (size_t)fat_sectors * SS) != 0) err("FAT copy %u differs from FAT 1", c + 1);
    }
    for (uint32_t c = 0; c <= max_cluster; c++) fat[c] = fat_get_raw(f0, c);

    if ((fat[0] & 0xFF) != media) err("FAT[0] media byte 0x%02X does not match boot sector 0x%02X", fat[0] & 0xFF, media);
    {   /* FAT[1] holds volume state bits that other systems clear on an unclean
         * shutdown (FAT16 bit 15, FAT32 bits 27/26); they are not corruption. */
        uint32_t state_bits = type == 16 ? 0x8000u : (type == 32 ? 0x0C000000u : 0u);
        if (!is_eoc(fat[1] | state_bits)) err("FAT[1] is not an end-of-chain marker (0x%X)", fat[1]);
    }

    /* Walk the tree. */
    if (type == 32) {
        uint32_t len = walk_chain(root_cluster, "/", 0);
        if (len) scan_dir(root_cluster, "/", 0, 0);
    } else {
        scan_dir(0, "/", 0, 0);
    }

    /* Allocation accounting. */
    uint32_t free_count = 0, lost = 0, bad = 0;
    for (uint32_t c = 2; c <= max_cluster; c++) {
        if (fat[c] == 0) free_count++;
        else if (is_bad(fat[c])) bad++;
        else if (!owned[c]) lost++;
    }
    if (lost) err("%u allocated cluster(s) are not reachable from any file (lost clusters)", lost);

    if (type == 32) {
        uint32_t fsinfo = rd16(boot + 48), backup = rd16(boot + 50);
        if (fsinfo && fsinfo != 0xFFFF) {
            uint8_t fs[SS];
            if (fsinfo >= reserved || read_sector(fsinfo, fs) != 0) err("FSInfo sector %u is outside the reserved area", fsinfo);
            else if (rd32(fs) != 0x41615252 || rd32(fs + 484) != 0x61417272 || rd32(fs + 508) != 0xAA550000)
                err("FSInfo signatures are invalid");
            else {
                uint32_t rec = rd32(fs + 488);
                if (rec != 0xFFFFFFFFu && rec != free_count)
                    err("FSInfo free cluster count is %u but the FAT has %u free", rec, free_count);
            }
        }
        if (backup && backup != 0xFFFF) {
            uint8_t bk[SS];
            if (backup >= reserved || read_sector(backup, bk) != 0) err("backup boot sector %u is outside the reserved area", backup);
            else if (memcmp(bk, boot, SS) != 0) err("backup boot sector differs from the primary one");
        }
    }

    if (verbose || !errors) {
        printf("%s: FAT%d, %u clusters of %u sectors, %u free, %u bad, %u FAT copies - %s\n", path, type, clusters, spc,
               free_count, bad, nfats, errors ? "ERRORS" : "clean");
    }
    free(f0); free(fx); free(fat); free(owned); fclose(img);
    return errors ? 1 : 0;
}
