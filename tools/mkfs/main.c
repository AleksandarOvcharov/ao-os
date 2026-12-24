/* mkfs-ao - AO OS's own FAT12/FAT16/FAT32 formatter (host tool).
 *
 *   mkfs-ao -F 12|16|32 [options] IMAGE
 *
 * Formats an existing image file (or block device) in place; the volume size is
 * the file size rounded down to whole 512-byte sectors. Create the file first,
 * e.g. `truncate -s 32M disk.img`.
 *
 * Options:
 *   -F TYPE          FAT type: 12, 16 or 32 (required)
 *   -n LABEL         volume label (11 chars max, also written to the root dir)
 *   -i HEXID         32-bit volume id (default: derived from the clock)
 *   -s SECTORS       sectors per cluster (power of two; default: by volume size
 *                    per the FAT spec tables, adjusted to fit the FAT type)
 *   -r ENTRIES       root directory entries, FAT12/16 only (default 512)
 *   -R SECTORS       reserved sectors (default 1, FAT32: 32)
 *   -f COUNT         number of FAT copies (default 2)
 *   --fsinfo SECTOR  FAT32 FSInfo sector (default 1)
 *   --backup SECTOR  FAT32 backup boot sector (default 6; FSInfo copy follows it)
 *   --keep-reserved  only write the sectors this tool owns inside the reserved
 *                    area (boot, FSInfo, backups); leave the rest untouched.
 *                    Needed for AO disks where stage2 + kernel live there.
 *   -q               quiet
 *
 * Writes a standards-conforming layout: BPB/EBPB, FAT copies with the media
 * and end-of-chain reserved entries, zeroed root directory, FAT32 root cluster,
 * FSInfo and backup boot sector. The boot sector carries a tiny "not
 * bootable" stub, like mkfs.fat's. */
#include "mkfs.h"
#include <stdlib.h>
#include <time.h>

static FILE* img;

static void die(const char* msg) {
    fprintf(stderr, "mkfs-ao: %s\n", msg);
    exit(1);
}

static void write_sector(uint32_t lba, const uint8_t* buf) {
    if (host_seek(img, (int64_t)lba * SS, SEEK_SET) != 0 || fwrite(buf, 1, SS, img) != SS)
        die("write error (image too small or read-only?)");
}

static void zero_sectors(uint32_t lba, uint32_t count) {
    static const uint8_t zero[SS];
    for (uint32_t i = 0; i < count; i++) write_sector(lba + i, zero);
}

static void set_fat_entry(uint8_t* fat, int type, uint32_t n, uint32_t v) {
    if (type == 12) {
        uint32_t o = n + n / 2;
        if (n & 1) { fat[o] = (uint8_t)((fat[o] & 0x0F) | ((v & 0x0F) << 4)); fat[o + 1] = (uint8_t)(v >> 4); }
        else       { fat[o] = (uint8_t)v; fat[o + 1] = (uint8_t)((fat[o + 1] & 0xF0) | ((v >> 8) & 0x0F)); }
    } else if (type == 16) {
        put16(fat + n * 2, (uint16_t)v);
    } else {
        put32(fat + n * 4, v & 0x0FFFFFFF);
    }
}

static uint32_t parse_u(const char* s, const char* what) {
    char* end; unsigned long v = strtoul(s, &end, 0);
    if (*s == '\0' || *end != '\0') { fprintf(stderr, "mkfs-ao: bad value for %s: %s\n", what, s); exit(2); }
    return (uint32_t)v;
}

int main(int argc, char** argv) {
    layout_t l; memset(&l, 0, sizeof(l));
    const char* path = 0; const char* label = 0;
    uint32_t volid = 0; int have_volid = 0, quiet = 0, keep_reserved = 0;
    uint32_t spc_req = 0, root_req = 0, res_req = 0, fsinfo_req = 0, backup_req = 0;
    int have_root = 0, have_res = 0, have_fsinfo = 0, have_backup = 0;
    l.nfats = 2;

    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        #define NEXT(what) (++i < argc ? argv[i] : (fprintf(stderr, "mkfs-ao: %s needs a value\n", what), exit(2), (char*)0))
        if (!strcmp(a, "-F")) l.type = (int)parse_u(NEXT("-F"), "-F");
        else if (!strcmp(a, "-n")) label = NEXT("-n");
        else if (!strcmp(a, "-i")) { volid = (uint32_t)strtoul(NEXT("-i"), 0, 16); have_volid = 1; }
        else if (!strcmp(a, "-s")) spc_req = parse_u(NEXT("-s"), "-s");
        else if (!strcmp(a, "-r")) { root_req = parse_u(NEXT("-r"), "-r"); have_root = 1; }
        else if (!strcmp(a, "-R")) { res_req = parse_u(NEXT("-R"), "-R"); have_res = 1; }
        else if (!strcmp(a, "-f")) l.nfats = parse_u(NEXT("-f"), "-f");
        else if (!strcmp(a, "--fsinfo")) { fsinfo_req = parse_u(NEXT("--fsinfo"), "--fsinfo"); have_fsinfo = 1; }
        else if (!strcmp(a, "--backup")) { backup_req = parse_u(NEXT("--backup"), "--backup"); have_backup = 1; }
        else if (!strcmp(a, "--keep-reserved")) keep_reserved = 1;
        else if (!strcmp(a, "-q")) quiet = 1;
        else if (a[0] == '-' && a[1]) { fprintf(stderr, "mkfs-ao: unknown option %s\n", a); return 2; }
        else path = a;
    }
    if (!path || (l.type != 12 && l.type != 16 && l.type != 32)) {
        fprintf(stderr, "usage: mkfs-ao -F 12|16|32 [-n LABEL] [-i HEXID] [-s SPC] [-r ROOTENT] [-R RESERVED]\n"
                        "               [-f NFATS] [--fsinfo N] [--backup N] [--keep-reserved] [-q] IMAGE\n");
        return 2;
    }
    if (l.nfats < 1 || l.nfats > 2) die("number of FATs must be 1 or 2");
    if (label && strlen(label) > 11) die("label is longer than 11 characters");
    if (spc_req && (spc_req > 128 || (spc_req & (spc_req - 1)))) die("sectors per cluster must be a power of two <= 128");

    img = fopen(path, "r+b");
    if (!img) { perror(path); return 1; }
    if (host_seek(img, 0, SEEK_END) != 0) die("cannot determine image size");
    int64_t bytes = host_tell(img);
    if (bytes < 0 || (uint64_t)bytes / SS > 0xFFFFFFFFu) die("image too large (max 2 TiB)");
    l.total = (uint32_t)((uint64_t)bytes / SS);

    l.reserved = have_res ? res_req : (l.type == 32 ? 32 : 1);
    l.root_entries = l.type == 32 ? 0 : (have_root ? root_req : 512);
    if (l.type != 32 && (l.root_entries == 0 || l.root_entries % 16)) die("root entries must be a non-zero multiple of 16");
    l.media = 0xF8; l.spt = 32; l.heads = 64;

    /* 1.44 MB floppy gets the classic geometry. */
    if (l.type == 12 && l.total == 2880 && !have_root && !spc_req) {
        l.media = 0xF0; l.spt = 18; l.heads = 2; l.root_entries = 224; spc_req = 1;
    }
    if (l.type == 32) {
        l.fsinfo = have_fsinfo ? fsinfo_req : 1;
        l.backup = have_backup ? backup_req : 6;
        if (l.fsinfo == 0 || l.fsinfo >= l.reserved || l.backup + 1 >= l.reserved || l.backup == 0 ||
            l.fsinfo == l.backup || l.fsinfo == l.backup + 1)
            die("FSInfo/backup sectors must lie inside the reserved area (try -R)");
        if (l.reserved > 0xFFFF) die("too many reserved sectors");
    }

    int ok = -1;
    if (spc_req) {
        ok = compute(&l, spc_req);
    } else {
        uint32_t pref = default_spc(l.type, l.total);
        ok = compute(&l, pref);
        /* Outside the valid cluster range for this type: take the nearest
         * cluster size that is inside it (larger first, then smaller). */
        for (uint32_t spc = pref << 1; spc <= 128 && ok != 0; spc <<= 1) ok = compute(&l, spc);
        for (uint32_t spc = pref >> 1; spc >= 1 && ok != 0; spc >>= 1) ok = compute(&l, spc);
    }
    if (ok != 0) {
        fprintf(stderr, "mkfs-ao: a %u-sector image cannot be formatted as FAT%d%s\n", l.total, l.type,
                spc_req ? " with that cluster size" : "");
        return 1;
    }
    if (l.reserved + l.nfats * l.fat_sectors + l.root_sectors >= l.total) die("image too small");

    if (!have_volid) volid = (uint32_t)time(0) * 2654435761u;

    /* ── Write ──────────────────────────────────────────────────────── */
    uint8_t sec[SS];
    if (!keep_reserved) zero_sectors(0, l.reserved);
    build_boot_sector(&l, sec, label, volid);
    write_sector(0, sec);

    if (l.type == 32) {
        uint8_t fsi[SS]; memset(fsi, 0, SS);
        put32(fsi + 0, 0x41615252);
        put32(fsi + 484, 0x61417272);
        put32(fsi + 488, l.clusters - 1);       /* free clusters (root uses one) */
        put32(fsi + 492, 3);                    /* next free hint */
        put32(fsi + 508, 0xAA550000);
        if (keep_reserved) { zero_sectors(l.fsinfo, 1); zero_sectors(l.backup, 2); }
        write_sector(l.fsinfo, fsi);
        write_sector(l.backup, sec);
        write_sector(l.backup + 1, fsi);
    }

    /* FAT copies: reserved entries only; everything else zero (free). */
    uint8_t* fat = (uint8_t*)calloc(l.fat_sectors, SS);
    if (!fat) die("out of memory");
    uint32_t eoc = l.type == 12 ? 0xFFF : (l.type == 16 ? 0xFFFF : 0x0FFFFFFF);
    set_fat_entry(fat, l.type, 0, (eoc & ~0xFFu) | l.media);
    set_fat_entry(fat, l.type, 1, eoc);
    if (l.type == 32) set_fat_entry(fat, l.type, 2, eoc);   /* root directory cluster */
    for (uint32_t c = 0; c < l.nfats; c++)
        for (uint32_t s = 0; s < l.fat_sectors; s++)
            write_sector(l.reserved + c * l.fat_sectors + s, fat + (size_t)s * SS);
    free(fat);

    /* Root directory (fixed area, or the first cluster for FAT32). */
    uint32_t root_lba = l.type == 32 ? l.first_data : l.reserved + l.nfats * l.fat_sectors;
    uint32_t root_len = l.type == 32 ? l.spc : l.root_sectors;
    zero_sectors(root_lba, root_len);
    if (label) {
        uint8_t ent[SS]; memset(ent, 0, SS);
        memset(ent, ' ', 11);
        for (int i = 0; i < 11 && label[i]; i++) ent[i] = (uint8_t)((label[i] >= 'a' && label[i] <= 'z') ? label[i] - 32 : label[i]);
        ent[11] = 0x08;                                     /* volume label */
        write_sector(root_lba, ent);
    }
    fflush(img);

    if (!quiet) {
        printf("mkfs-ao: FAT%d, %u sectors, %u reserved, %u FAT(s) x %u sectors, %u root sectors\n",
               l.type, l.total, l.reserved, l.nfats, l.fat_sectors, l.root_sectors);
        printf("layout: type=%d reserved=%u nfats=%u fat_sectors=%u root_sectors=%u spc=%u clusters=%u first_data=%u\n",
               l.type, l.reserved, l.nfats, l.fat_sectors, l.root_sectors, l.spc, l.clusters, l.first_data);
    }
    fclose(img);
    return 0;
}
