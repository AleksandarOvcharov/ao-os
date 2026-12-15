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
#include "hostio.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SS 512u

typedef struct {
    int type;                 /* 12 / 16 / 32 */
    uint32_t total;           /* sectors */
    uint32_t reserved, nfats, fat_sectors;
    uint32_t root_entries, root_sectors;
    uint32_t spc, clusters, first_data;
    uint32_t fsinfo, backup;  /* FAT32 only */
    uint8_t media;
    uint16_t spt, heads;
} layout_t;

static FILE* img;

static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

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

static uint64_t fat_bytes(int type, uint32_t entries) {
    if (type == 12) return ((uint64_t)entries * 3 + 1) / 2;
    if (type == 16) return (uint64_t)entries * 2;
    return (uint64_t)entries * 4;
}

static int cluster_range_ok(int type, uint32_t clusters) {
    if (type == 12) return clusters >= 1 && clusters < 4085;
    if (type == 16) return clusters >= 4085 && clusters < 65525;
    return clusters >= 65525 && clusters < 0x0FFFFFF5u;
}

/* Preferred cluster size by volume size, after the FAT specification's
 * DskSizeToSecPerClus tables (which mkfs.fat also roughly follows): the
 * smallest possible clusters would give needlessly huge FATs. */
static uint32_t default_spc(int type, uint32_t total) {
    if (type == 16) {
        if (total <= 32680)   return 2;      /* up to ~16 MiB */
        if (total <= 262144)  return 4;      /* 128 MiB */
        if (total <= 524288)  return 8;      /* 256 MiB */
        if (total <= 1048576) return 16;     /* 512 MiB */
        if (total <= 2097152) return 32;     /* 1 GiB */
        return 64;                           /* 2 GiB and up */
    }
    if (type == 32) {
        if (total <= 532480)   return 1;     /* up to 260 MiB */
        if (total <= 16777216) return 8;     /* 8 GiB */
        if (total <= 33554432) return 16;    /* 16 GiB */
        if (total <= 67108864) return 32;    /* 32 GiB */
        return 64;
    }
    return 1;                                /* FAT12: smallest that fits */
}

/* Fills the geometry-dependent fields; returns 0 on success. */
static int compute(layout_t* l, uint32_t spc) {
    l->spc = spc;
    l->root_sectors = (l->root_entries * 32 + SS - 1) / SS;
    uint32_t fat = 1;
    for (int i = 0; i < 64; i++) {
        uint64_t used = (uint64_t)l->reserved + l->root_sectors + (uint64_t)l->nfats * fat;
        if (used >= l->total) return -1;
        uint32_t clusters = (uint32_t)((l->total - used) / spc);
        uint32_t need = (uint32_t)((fat_bytes(l->type, clusters + 2) + SS - 1) / SS);
        if (need <= fat) { l->clusters = clusters; break; }
        fat = need;
        if (i == 63) return -1;
    }
    l->fat_sectors = fat;
    l->first_data = l->reserved + l->nfats * fat + l->root_sectors;
    if (l->first_data >= l->total) return -1;
    l->clusters = (l->total - l->first_data) / spc;
    return cluster_range_ok(l->type, l->clusters) ? 0 : -1;
}

/* mkfs.fat-style "not a bootable disk" real-mode stub. `msg_addr` is where the
 * message ends up in memory (0x7C00 + offset in the sector). */
static size_t boot_stub(uint8_t* out, uint16_t msg_addr) {
    static const uint8_t code[] = {
        0x0E, 0x1F,                    /* push cs; pop ds              */
        0xBE, 0, 0,                    /* mov si, msg   (patched)      */
        0xAC,                          /* lodsb                        */
        0x22, 0xC0,                    /* and al, al                   */
        0x74, 0x0B,                    /* jz  wait                     */
        0x56,                          /* push si                      */
        0xB4, 0x0E,                    /* mov ah, 0x0E                 */
        0xBB, 0x07, 0x00,              /* mov bx, 7                    */
        0xCD, 0x10,                    /* int 0x10                     */
        0x5E,                          /* pop si                       */
        0xEB, 0xF0,                    /* jmp lodsb                    */
        0x32, 0xE4,                    /* wait: xor ah, ah             */
        0xCD, 0x16,                    /* int 0x16                     */
        0xCD, 0x19,                    /* int 0x19                     */
        0xEB, 0xFE                     /* jmp $                        */
    };
    static const char msg[] = "\r\nThis is not a bootable disk. Insert a bootable disk and press a key.\r\n";
    memcpy(out, code, sizeof(code));
    uint16_t addr = (uint16_t)(msg_addr + sizeof(code));
    put16(out + 3, addr);
    memcpy(out + sizeof(code), msg, sizeof(msg));
    return sizeof(code) + sizeof(msg);
}

static void build_boot_sector(const layout_t* l, uint8_t* b, const char* label, uint32_t volid) {
    memset(b, 0, SS);
    b[0] = 0xEB; b[1] = l->type == 32 ? 0x58 : 0x3C; b[2] = 0x90;
    memcpy(b + 3, "AOMKFS  ", 8);
    put16(b + 11, SS);
    b[13] = (uint8_t)l->spc;
    put16(b + 14, (uint16_t)l->reserved);
    b[16] = (uint8_t)l->nfats;
    put16(b + 17, (uint16_t)l->root_entries);
    if (l->total < 65536 && l->type != 32) put16(b + 19, (uint16_t)l->total);
    else put32(b + 32, l->total);
    b[21] = l->media;
    if (l->type != 32) put16(b + 22, (uint16_t)l->fat_sectors);
    put16(b + 24, l->spt);
    put16(b + 26, l->heads);
    put32(b + 28, 0);                          /* hidden sectors */

    char lab[11]; memset(lab, ' ', sizeof(lab));
    if (label) for (int i = 0; i < 11 && label[i]; i++) lab[i] = (label[i] >= 'a' && label[i] <= 'z') ? (char)(label[i] - 32) : label[i];
    if (!label) memcpy(lab, "NO NAME    ", 11);

    uint8_t drive = l->media == 0xF0 ? 0x00 : 0x80;
    size_t stub_off;
    if (l->type == 32) {
        put32(b + 36, l->fat_sectors);
        put16(b + 40, 0);                      /* flags: mirror FATs */
        put16(b + 42, 0);                      /* version 0.0 */
        put32(b + 44, 2);                      /* root cluster */
        put16(b + 48, (uint16_t)l->fsinfo);
        put16(b + 50, (uint16_t)l->backup);
        b[64] = drive; b[66] = 0x29;
        put32(b + 67, volid);
        memcpy(b + 71, lab, 11);
        memcpy(b + 82, "FAT32   ", 8);
        stub_off = 90;
    } else {
        b[36] = drive; b[38] = 0x29;
        put32(b + 39, volid);
        memcpy(b + 43, lab, 11);
        memcpy(b + 54, l->type == 16 ? "FAT16   " : "FAT12   ", 8);
        stub_off = 62;
    }
    boot_stub(b + stub_off, (uint16_t)(0x7C00 + stub_off));
    b[510] = 0x55; b[511] = 0xAA;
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
