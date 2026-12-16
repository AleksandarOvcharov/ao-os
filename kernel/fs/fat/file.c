/* Reading, writing, deleting and listing files. */
#include "fat_internal.h"

int fat_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    fat_dir_entry_t e; if (!fat_available() || find_entry(current_cluster, name, &e, 0) || (e.attr & ATTR_DIRECTORY)) return -1;
    if (e.size > max_size) { *size = e.size; return -1; }
    uint32_t c = entry_cluster(&e), done = 0;
    uint32_t cycle_anchor = c, cycle_power = 1, cycle_length = 0;
    while (done < e.size) {
        if (!valid_data_cluster(c)) { *size = done; return -1; }
        for (uint32_t s = 0; s < bpb.sectors_per_cluster && done < e.size; s++) {
            uint8_t sec[SECTOR_SIZE]; if (ata_read_sector(cluster_sector(c) + s, sec) != 0) return -1;
            uint32_t n = e.size - done; if (n > SECTOR_SIZE) n = SECTOR_SIZE;
            memcpy(buffer + done, sec, n); done += n;
        }
        if (done < e.size) {
            uint32_t next;
            int terminal;
            if (checked_next(c, &next, &terminal) != 0 || terminal) { *size = done; return -1; }
            c = next;
            cycle_length++;
            if (c == cycle_anchor) { *size = done; return -1; }
            if (cycle_length == cycle_power) {
                cycle_anchor = c;
                cycle_power <<= 1;
                cycle_length = 0;
            }
        }
    }
    *size = done; return done == e.size ? 0 : -1;
}

int fat_create(const char* name, const char* data, uint32_t size) {
    if (!fat_available() || !name || !*name) return -1;
    fat_dir_entry_t e; int index;
    if (find_entry(current_cluster, name, &e, &index) == 0) {
        if (e.attr & ATTR_DIRECTORY) return -1;
        free_chain(entry_cluster(&e));
    } else {
        index = free_entry_index(current_cluster); if (index < 0) return -1;
        memset(&e, 0, sizeof(e)); char sfn[11]; make_sfn(name, sfn);
        memcpy(e.name, sfn, 8); memcpy(e.ext, sfn + 8, 3); e.attr = 0x20;
    }
    uint32_t first = 0, prev = 0, written = 0;
    while (written < size || (!size && !first)) {
        uint32_t c = alloc_cluster(); if (!c) { free_chain(first); return -1; }
        if (!first) first = c;
        if (prev && fat_set(prev, c) != 0) { free_chain(first); return -1; }
        for (uint32_t s = 0; s < bpb.sectors_per_cluster && written < size; s++) {
            uint8_t sec[SECTOR_SIZE]; memset(sec, 0, sizeof(sec));
            uint32_t n = size - written; if (n > SECTOR_SIZE) n = SECTOR_SIZE;
            memcpy(sec, data + written, n); if (ata_write_sector(cluster_sector(c) + s, sec) != 0) { free_chain(first); return -1; }
            written += n;
        }
        prev = c;
    }
    set_entry_cluster(&e, first); e.size = size; return dir_write(current_cluster, index, &e);
}

int fat_delete(const char* name) {
    fat_dir_entry_t e; int i;
    if (find_entry(current_cluster, name, &e, &i) || (e.attr & ATTR_DIRECTORY)) return -1;
    free_chain(entry_cluster(&e)); e.name[0] = (char)0xE5; return dir_write(current_cluster, i, &e);
}

int fat_list(void** entries, int* count) {
    *count = 0;
    for (int i = 0; i < MAX_DIR_ENTRIES; i++) {
        fat_dir_entry_t e; if (dir_read(current_cluster, i, &e) != 0 || (uint8_t)e.name[0] == 0) break;
        if ((uint8_t)e.name[0] == 0xE5 || e.attr == ATTR_LFN || (e.attr & ATTR_VOLUME_ID)) continue;
        fs_file_info_t* f = &file_list[(*count)++]; memset(f, 0, sizeof(*f)); int p = 0;
        for (int j = 0; j < 8 && e.name[j] != ' '; j++) f->name[p++] = e.name[j];
        if (!(e.attr & ATTR_DIRECTORY) && e.ext[0] != ' ') { f->name[p++] = '.'; for (int j = 0; j < 3 && e.ext[j] != ' '; j++) f->name[p++] = e.ext[j]; }
        f->size = e.size; f->used = 1; f->is_directory = !!(e.attr & ATTR_DIRECTORY);
    }
    *entries = file_list; return 0;
}
