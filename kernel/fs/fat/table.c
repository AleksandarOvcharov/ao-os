/* The allocation table: cluster chains and allocation. The entry format is the
 * variant's business. */
#include "fat_internal.h"

uint32_t entry_cluster(const fat_dir_entry_t* e) {
    uint32_t c = e->cluster_low;
    if (variant->wide_clusters) c |= (uint32_t)e->cluster_high << 16;
    return c;
}

void set_entry_cluster(fat_dir_entry_t* e, uint32_t c) {
    e->cluster_low = (uint16_t)c;
    e->cluster_high = variant->wide_clusters ? (uint16_t)(c >> 16) : 0;
}

int is_eoc(uint32_t c) {
    return c >= variant->eoc_min;
}

int valid_data_cluster(uint32_t c) {
    return c >= 2 && c < cluster_count + 2;
}

/* Advance a corruption-check cursor. EOC is a normal terminal state; zero,
   reserved/bad values and references outside the data area are invalid. */
int checked_next(uint32_t c, uint32_t* next, int* terminal) {
    uint32_t value;
    if (!valid_data_cluster(c)) return -1;
    value = fat_get(c);
    if (is_eoc(value)) { *terminal = 1; *next = value; return 0; }
    if (!valid_data_cluster(value)) return -1;
    *terminal = 0; *next = value; return 0;
}

uint32_t cluster_sector(uint32_t c) {
    return first_data + (c - 2) * bpb.sectors_per_cluster;
}

/* A read error ends the chain. */
uint32_t fat_get(uint32_t cluster) {
    uint32_t value;
    return variant->read_entry(bpb.reserved_sectors, cluster, &value) == 0 ? value : variant->eoc;
}

int fat_set(uint32_t cluster, uint32_t value) {
    for (uint32_t i = 0; i < bpb.fat_count; i++)
        if (variant->write_entry(bpb.reserved_sectors + i * fat_size, cluster, value) != 0) return -1;
    return 0;
}

static void allocation_changed(int delta, uint32_t next_free) {
    if (variant->allocation_changed) variant->allocation_changed(delta, next_free);
}

uint32_t alloc_cluster(void) {
    for (uint32_t c = next_free; c < cluster_count + 2; c++) {
        if (fat_get(c) == 0) {
            if (fat_set(c, variant->eoc) != 0) return 0;
            next_free = c + 1;
            allocation_changed(-1, c + 1);
            return c;
        }
    }
    return 0;
}

int clear_cluster(uint32_t c) {
    static uint8_t zeros[8 * SECTOR_SIZE];      /* not const: that would be in the kernel's file */
    for (uint32_t s = 0, n; s < bpb.sectors_per_cluster; s += n) {
        n = bpb.sectors_per_cluster - s < 8 ? bpb.sectors_per_cluster - s : 8;
        if (disk_write(cluster_sector(c) + s, n, zeros) != 0) return -1;
    }
    return 0;
}

void free_chain(uint32_t c) {
    while (c >= 2 && c < cluster_count + 2) {
        uint32_t next = fat_get(c);
        fat_set(c, 0);
        if (c < next_free) next_free = c;
        allocation_changed(1, c);
        if (is_eoc(next) || next < 2) break;
        c = next;
    }
}
