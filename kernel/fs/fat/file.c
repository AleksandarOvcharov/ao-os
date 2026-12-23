/* Reading, writing, deleting and listing files. */
#include "fat_internal.h"

int fat_read(const char* name, char* buffer, uint32_t* size, uint32_t max_size) {
    fat_dir_entry_t e; if (!fat_available() || find_entry(current_cluster, name, &e, 0) || (e.attr & ATTR_DIRECTORY)) return -1;
    *size = e.size;                    /* tells the caller the file exists, even if reading fails */
    if (e.size > max_size) return -1;
    uint32_t c = entry_cluster(&e), done = 0;
    uint32_t cycle_anchor = c, cycle_power = 1, cycle_length = 0;
    while (done < e.size) {
        if (!valid_data_cluster(c)) { *size = done; return -1; }
        for (uint32_t s = 0; s < bpb.sectors_per_cluster && done < e.size; s++) {
            uint8_t sec[SECTOR_SIZE]; if (disk_read_sector(cluster_sector(c) + s, sec) != 0) return -1;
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

/* Moves *c forward n clusters along its chain. 0, or -1 if the chain is too short or damaged. */
static int skip_clusters(uint32_t* c, uint32_t n) {
    for (; n > 0; n--) {
        uint32_t next; int terminal;
        if (!valid_data_cluster(*c) || checked_next(*c, &next, &terminal) != 0 || terminal) return -1;
        *c = next;
    }
    return 0;
}

/* Up to len bytes of the file from byte offset; the count, 0 at the end, -1 on error. */
int fat_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    fat_dir_entry_t e;
    if (!fat_available() || find_entry(current_cluster, name, &e, 0) || (e.attr & ATTR_DIRECTORY)) return -1;
    if (offset >= e.size) return 0;
    if (len > e.size - offset) len = e.size - offset;
    uint32_t cluster_bytes = bpb.sectors_per_cluster * SECTOR_SIZE;
    uint32_t c = entry_cluster(&e), done = 0, pos = offset % cluster_bytes;
    if (skip_clusters(&c, offset / cluster_bytes) != 0) return -1;
    while (done < len) {
        if (pos == cluster_bytes) {
            uint32_t next; int terminal;
            if (checked_next(c, &next, &terminal) != 0 || terminal) return done ? (int)done : -1;
            c = next; pos = 0;
        }
        if (!valid_data_cluster(c)) return done ? (int)done : -1;
        uint8_t sec[SECTOR_SIZE];
        if (disk_read_sector(cluster_sector(c) + pos / SECTOR_SIZE, sec) != 0) return done ? (int)done : -1;
        uint32_t in_sec = pos % SECTOR_SIZE, n = SECTOR_SIZE - in_sec;
        if (n > len - done) n = len - done;
        memcpy(buffer + done, sec + in_sec, n);
        done += n; pos += n;
    }
    return (int)done;
}

/* Adds data to the end of an existing file, growing its cluster chain. If the
 * disk fills up, what fitted stays in the file and -1 is returned. */
int fat_append(const char* name, const char* data, uint32_t len) {
    fat_dir_entry_t e; int index;
    if (!fat_available() || find_entry(current_cluster, name, &e, &index) || (e.attr & ATTR_DIRECTORY)) return -1;
    if (e.size + len < e.size) return -1;
    uint32_t cluster_bytes = bpb.sectors_per_cluster * SECTOR_SIZE;
    uint32_t c = entry_cluster(&e), pos = 0, done = 0, first = 0;
    if (!c) {
        c = first = alloc_cluster();
        if (!c) return -1;
    } else if (e.size) {
        if (skip_clusters(&c, (e.size - 1) / cluster_bytes) != 0) return -1;
        pos = (e.size - 1) % cluster_bytes + 1;     /* bytes already in the last cluster */
    }
    int result = 0;
    while (done < len) {
        if (pos == cluster_bytes) {
            uint32_t next = alloc_cluster();
            if (!next || fat_set(c, next) != 0) { result = -1; break; }
            c = next; pos = 0;
        }
        uint8_t sec[SECTOR_SIZE];
        uint32_t lba = cluster_sector(c) + pos / SECTOR_SIZE, in_sec = pos % SECTOR_SIZE, n = SECTOR_SIZE - in_sec;
        if (n > len - done) n = len - done;
        if (disk_read_sector(lba, sec) != 0) { result = -1; break; }
        memcpy(sec + in_sec, data + done, n);
        if (disk_write_sector(lba, sec) != 0) { result = -1; break; }
        done += n; pos += n;
    }
    if (first) set_entry_cluster(&e, first);
    e.size += done;
    if (dir_write(current_cluster, index, &e) != 0) return -1;
    return result;
}

/* Writes at offset, which may be anywhere up to the end of the file: bytes
 * inside it are replaced, the rest is added. 0 or -1. */
int fat_write_at(const char* name, uint32_t offset, const char* data, uint32_t len) {
    fat_dir_entry_t e;
    if (!fat_available() || find_entry(current_cluster, name, &e, 0) || (e.attr & ATTR_DIRECTORY)) return -1;
    if (offset > e.size) return -1;
    uint32_t over = e.size - offset < len ? e.size - offset : len;      /* bytes that replace old ones */
    uint32_t cluster_bytes = bpb.sectors_per_cluster * SECTOR_SIZE;
    uint32_t c = entry_cluster(&e), pos = offset % cluster_bytes, done = 0;
    if (skip_clusters(&c, over ? offset / cluster_bytes : 0) != 0) return -1;
    while (done < over) {
        if (pos == cluster_bytes) {
            uint32_t next; int terminal;
            if (checked_next(c, &next, &terminal) != 0 || terminal) return -1;
            c = next; pos = 0;
        }
        if (!valid_data_cluster(c)) return -1;
        uint8_t sec[SECTOR_SIZE];
        uint32_t lba = cluster_sector(c) + pos / SECTOR_SIZE, in_sec = pos % SECTOR_SIZE, n = SECTOR_SIZE - in_sec;
        if (n > over - done) n = over - done;
        if (disk_read_sector(lba, sec) != 0) return -1;
        memcpy(sec + in_sec, data + done, n);
        if (disk_write_sector(lba, sec) != 0) return -1;
        done += n; pos += n;
    }
    return len > over ? fat_append(name, data + over, len - over) : 0;
}

int fat_create(const char* name, const char* data, uint32_t size) {
    if (!fat_available() || !name || !*name) return -1;
    fat_dir_entry_t e; int index; uint32_t old = 0;
    if (find_entry(current_cluster, name, &e, &index) == 0) {
        if (e.attr & ATTR_DIRECTORY) return -1;
        old = entry_cluster(&e);       /* freed only once the new data is in place */
    } else {
        index = -1;
        memset(&e, 0, sizeof(e)); e.attr = 0x20;
    }
    uint32_t first = 0, prev = 0, written = 0;
    while (written < size || (!size && !first)) {
        uint32_t c = alloc_cluster(); if (!c) { free_chain(first); return -1; }
        if (!first) first = c;
        if (prev && fat_set(prev, c) != 0) { free_chain(first); return -1; }
        for (uint32_t s = 0; s < bpb.sectors_per_cluster && written < size; s++) {
            uint8_t sec[SECTOR_SIZE]; memset(sec, 0, sizeof(sec));
            uint32_t n = size - written; if (n > SECTOR_SIZE) n = SECTOR_SIZE;
            memcpy(sec, data + written, n); if (disk_write_sector(cluster_sector(c) + s, sec) != 0) { free_chain(first); return -1; }
            written += n;
        }
        prev = c;
    }
    set_entry_cluster(&e, first); e.size = size;
    if (index >= 0) {
        if (dir_write(current_cluster, index, &e) != 0) { free_chain(first); return -1; }
        free_chain(old); return 0;
    }
    if (add_entry(current_cluster, name, &e) != 0) { free_chain(first); return -1; }
    return 0;
}

int fat_delete(const char* name) {
    fat_dir_entry_t e; int i;
    if (find_entry(current_cluster, name, &e, &i) || (e.attr & ATTR_DIRECTORY)) return -1;
    free_chain(entry_cluster(&e)); return remove_entry(current_cluster, i);
}

int fat_list(void** entries, int* count) {
    fat_dir_entry_t e;
    char name[FS_MAX_FILENAME];
    int next = 0;
    *count = 0;
    while (*count < MAX_DIR_ENTRIES && list_entry(current_cluster, &next, &e, name) == 0) {
        fs_file_info_t* f = &file_list[(*count)++]; memset(f, 0, sizeof(*f));
        strcpy(f->name, name);
        f->size = e.size; f->used = 1; f->is_directory = !!(e.attr & ATTR_DIRECTORY);
    }
    *entries = file_list; return 0;
}
