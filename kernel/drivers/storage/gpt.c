/* GPT: a header and a table at the start of the disk, and a copy of both at its end. */
#include "gpt.h"
#include "disk.h"
#include "string.h"

#define SECTOR       512
#define ENTRY        128
#define ENTRIES      128                        /* what everybody makes; a table with more is not read */
#define TABLE        (ENTRY * ENTRIES / SECTOR)
#define ALIGN        2048u                      /* partitions start at whole megabytes */

typedef struct __attribute__((packed)) {
    uint8_t  magic[8];
    uint32_t version, size, sum, zero;
    uint64_t here, other, first, last;          /* this header, its copy, and what partitions may use */
    uint8_t  id[16];
    uint64_t table;
    uint32_t count, each, table_sum;
} header_t;

typedef struct __attribute__((packed)) {
    uint8_t  type[16], id[16];
    uint64_t first, last, flags;
    uint16_t name[36];
} entry_t;
_Static_assert(sizeof(header_t) == 92 && sizeof(entry_t) == ENTRY, "GPT structures have the wrong size");

static const uint8_t EFI[16] = { 0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11, 0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B };

static header_t header;
static entry_t entries[ENTRIES];

static uint32_t crc32(const void* data, uint32_t bytes) {
    uint32_t c = 0xFFFFFFFF;
    for (const uint8_t* p = data; bytes--; p++) {
        c ^= *p;
        for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
    }
    return ~c;
}

static uint32_t sum_of(header_t h) {
    h.sum = 0;
    return crc32(&h, sizeof h);
}

static int read_header(uint32_t at, header_t* h) {
    uint8_t sector[SECTOR];
    if (disk_read_sector(at, sector) != 0) return -1;
    memcpy(h, sector, sizeof *h);
    return memcmp(h->magic, "EFI PART", 8) == 0 && h->size == sizeof *h && h->sum == sum_of(*h) && h->here == at &&
           h->each == ENTRY && h->count && h->count <= ENTRIES && h->table < 0xFFFFFFFF - TABLE && h->first <= h->last ? 0 : -1;
}

static int read_table(uint32_t at) {
    if (read_header(at, &header) != 0) return -1;
    memset(entries, 0, sizeof entries);
    for (uint32_t s = 0; s * SECTOR < header.count * ENTRY; s++)
        if (disk_read_sector((uint32_t)header.table + s, (uint8_t*)entries + s * SECTOR) != 0) return -1;
    return crc32(entries, header.count * ENTRY) == header.table_sum ? 0 : -1;
}

int gpt_open(void) {
    uint8_t sector[SECTOR];
    int protects = 0;                           /* without this a table is left over from what the disk was before */
    if (disk_read_sector(0, sector) != 0 || sector[510] != 0x55 || sector[511] != 0xAA) return 0;
    for (int i = 0; i < 4; i++) protects |= sector[446 + 16 * i + 4] == 0xEE;
    uint32_t size = disk_get_sector_count();
    return protects && (read_table(1) == 0 || (size && read_table(size - 1) == 0)) ? (int)header.count : 0;
}

static int in_use(const entry_t* e) {
    static const uint8_t none[16];
    return memcmp(e->type, none, 16) != 0;
}

int gpt_partition(int i, uint32_t* start, uint32_t* sectors) {
    const entry_t* e = &entries[i];
    if (!in_use(e) || e->first < 2 || e->last < e->first || e->last >= 0xFFFFFFFF) return -1;
    *start = (uint32_t)e->first;
    *sectors = (uint32_t)(e->last - e->first + 1);
    return 0;
}

int gpt_is_efi(int i) { return memcmp(entries[i].type, EFI, 16) == 0; }

/* How many sectors from here on are free. */
static uint32_t free_from(uint64_t from) {
    uint64_t end = (header.last < 0xFFFFFFFE ? header.last : 0xFFFFFFFE) + 1;
    for (int i = 0; i < ENTRIES; i++) {
        const entry_t* e = &entries[i];
        if (!in_use(e) || e->last < from) continue;
        if (e->first <= from) return 0;
        if (e->first < end) end = e->first;
    }
    return end > from ? (uint32_t)(end - from) & ~(ALIGN - 1) : 0;
}

uint32_t gpt_free(uint32_t* start) {
    uint32_t most = 0;
    if (header.here != 1 || header.other >= disk_get_sector_count()) return 0;     /* the copy may be old, and somebody's data where it says free */
    for (int i = -1; i < ENTRIES; i++) {        /* a free piece begins at the start or behind a partition */
        if (i >= 0 && !in_use(&entries[i])) continue;
        uint64_t from = i < 0 ? header.first : entries[i].last + 1;
        if (from < header.first || from > 0xFFFFFFFF - ALIGN) continue;
        from = (from + ALIGN - 1) & ~(uint64_t)(ALIGN - 1);
        uint32_t n = free_from(from);
        if (n > most) { most = n; *start = (uint32_t)from; }
    }
    return most;
}

void gpt_new(const uint8_t id[16]) {
    uint32_t last = disk_get_sector_count() - 1;
    memset(entries, 0, sizeof entries);
    header = (header_t){ .version = 0x10000, .size = sizeof header, .here = 1, .other = last, .first = 2 + TABLE, .last = last - TABLE - 1,
                         .table = 2, .count = ENTRIES, .each = ENTRY };
    memcpy(header.magic, "EFI PART", 8);
    memcpy(header.id, id, 16);
}

static int write_table(header_t h) {
    uint8_t sector[SECTOR] = { 0 };
    h.sum = sum_of(h);
    memcpy(sector, &h, sizeof h);
    for (uint32_t s = 0; s * SECTOR < h.count * ENTRY; s++)
        if (disk_write_sector((uint32_t)h.table + s, (const uint8_t*)entries + s * SECTOR) != 0) return -1;
    return disk_write_sector((uint32_t)h.here, sector);
}

int gpt_add(uint32_t start, uint32_t sectors, const uint8_t id[16]) {
    uint32_t i = 0, table = (header.count * ENTRY + SECTOR - 1) / SECTOR, size = disk_get_sector_count();
    while (i < header.count && in_use(&entries[i])) i++;
    if (i == header.count || start < header.first || !sectors || sectors > free_from(start) || header.here != 1 || header.table + table > header.first ||
        header.other >= size || header.other < header.last + 1 + table) return -1;
    entries[i] = (entry_t){ .first = start, .last = (uint64_t)start + sectors - 1, .name = { 'A', 'O', ' ', 'O', 'S' } };
    memcpy(entries[i].type, EFI, 16);
    memcpy(entries[i].id, id, 16);
    header.table_sum = crc32(entries, header.count * ENTRY);
    header_t copy = header;
    copy.here = header.other;
    copy.other = 1;
    copy.table = header.other - table;
    return write_table(copy) == 0 ? write_table(header) : -1;      /* one of the two is whole at any moment */
}

void gpt_protect(uint8_t* boot_sector) {
    static const uint8_t all[8] = { 0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF };
    uint32_t start = 1, sectors = disk_get_sector_count() - 1;
    memset(boot_sector + 446, 0, 64);
    memcpy(boot_sector + 446, all, 8);
    memcpy(boot_sector + 454, &start, 4);
    memcpy(boot_sector + 458, &sectors, 4);
    boot_sector[510] = 0x55; boot_sector[511] = 0xAA;
}
