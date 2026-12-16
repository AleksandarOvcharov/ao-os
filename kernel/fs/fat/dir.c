/* Directory entries and 8.3 names. */
#include "fat_internal.h"

/* Resolve a directory entry index to its sector and byte offset. */
static int dir_location(uint32_t dir, int index, uint32_t* sector, uint32_t* offset) {
    if (dir == 0 && type != FAT_TYPE_32) {
        if ((uint32_t)index >= bpb.root_entries) return -1;
        *sector = bpb.reserved_sectors + bpb.fat_count * fat_size + (uint32_t)index / 16;
        *offset = ((uint32_t)index % 16) * DIR_ENTRY_SIZE;
        return 0;
    }
    uint32_t c = dir ? dir : root_cluster;
    uint32_t per_cluster = bpb.sectors_per_cluster * 16;
    uint32_t skip = (uint32_t)index / per_cluster;
    while (skip--) {
        c = fat_get(c);
        if (is_eoc(c) || c < 2) return -1;
    }
    uint32_t within = (uint32_t)index % per_cluster;
    *sector = cluster_sector(c) + within / 16;
    *offset = (within % 16) * DIR_ENTRY_SIZE;
    return 0;
}

int dir_read(uint32_t dir, int index, fat_dir_entry_t* e) {
    uint8_t sec[SECTOR_SIZE]; uint32_t sector, offset;
    if (dir_location(dir, index, &sector, &offset) != 0 || ata_read_sector(sector, sec) != 0) return -1;
    memcpy(e, sec + offset, sizeof(*e)); return 0;
}

int dir_write(uint32_t dir, int index, const fat_dir_entry_t* e) {
    uint8_t sec[SECTOR_SIZE]; uint32_t sector, offset;
    if (dir_location(dir, index, &sector, &offset) != 0 || ata_read_sector(sector, sec) != 0) return -1;
    memcpy(sec + offset, e, sizeof(*e)); return ata_write_sector(sector, sec);
}

void make_sfn(const char* input, char out[11]) {
    memset(out, ' ', 11); int i = 0, p = 0;
    while (input[p] && input[p] != '.' && i < 8) {
        char c = input[p++]; out[i++] = c >= 'a' && c <= 'z' ? c - 32 : c;
    }
    while (input[p] && input[p] != '.') p++;
    if (input[p] == '.') p++;
    i = 8;
    while (input[p] && i < 11) {
        char c = input[p++]; out[i++] = c >= 'a' && c <= 'z' ? c - 32 : c;
    }
}

static int name_match(const fat_dir_entry_t* e, const char* name) {
    char sfn[11]; make_sfn(name, sfn);
    for (int i = 0; i < 8; i++) if (e->name[i] != sfn[i]) return 0;
    for (int i = 0; i < 3; i++) if (e->ext[i] != sfn[8 + i]) return 0;
    return 1;
}

int find_entry(uint32_t dir, const char* name, fat_dir_entry_t* out, int* out_index) {
    for (int i = 0; i < MAX_DIR_ENTRIES; i++) {
        fat_dir_entry_t e; if (dir_read(dir, i, &e) != 0) break;
        if ((uint8_t)e.name[0] == 0) break;
        if ((uint8_t)e.name[0] == 0xE5 || e.attr == ATTR_LFN || (e.attr & ATTR_VOLUME_ID)) continue;
        if (name_match(&e, name)) { if (out) *out = e; if (out_index) *out_index = i; return 0; }
    }
    return -1;
}

int free_entry_index(uint32_t dir) {
    for (int i = 0; i < MAX_DIR_ENTRIES; i++) {
        fat_dir_entry_t e;
        if (dir_read(dir, i, &e) != 0) {
            /* FAT32 roots and all subdirectories are cluster chains. */
            if (dir == 0 && type != FAT_TYPE_32) return -1;
            uint32_t c = dir ? dir : root_cluster;
            while (1) { uint32_t next = fat_get(c); if (is_eoc(next)) break; if (next < 2) return -1; c = next; }
            uint32_t added = alloc_cluster();
            if (!added || fat_set(c, added) != 0) return -1;
            return i;
        }
        if ((uint8_t)e.name[0] == 0 || (uint8_t)e.name[0] == 0xE5) return i;
    }
    return -1;
}
