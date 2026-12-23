/* /proc: processes and network state. */
#include "../fs_internal.h"

static fs_file_info_t proc_entries[2];

static void append_str(char* b, uint32_t* p, uint32_t max, const char* s) {
    while (*s && *p + 1 < max) b[(*p)++] = *s++;
}

static void append_u64(char* b, uint32_t* p, uint32_t max, uint64_t v) {
    char tmp[24]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < (int)sizeof(tmp)) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0 && *p + 1 < max) b[(*p)++] = tmp[--n];
}

static int proc_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    if (!path) return -1;
    if (max_size == 0) return -1;
    if (strcmp(path, "net/arp") == 0) return net_format_arp_cache(buffer, size, max_size);
    if (strcmp(path, "net/dev") == 0) return net_format_device_stats(buffer, size, max_size);
    if (strcmp(path, "net/udp") == 0) return net_format_udp(buffer, size, max_size);
    if (strcmp(path, "processes") != 0) return -1;
    uint32_t pos = 0;
    process_t* list = 0;
    int count = process_list(&list);
    append_str(buffer, &pos, max_size, "PID STATE NAME\n");
    for (int i = 0; i < count; i++) {
        if (list[i].state == PROC_UNUSED) continue;
        append_u64(buffer, &pos, max_size, list[i].pid);
        append_str(buffer, &pos, max_size, " ");
        append_str(buffer, &pos, max_size, process_state_name(list[i].state));
        append_str(buffer, &pos, max_size, " ");
        append_str(buffer, &pos, max_size, list[i].name);
        append_str(buffer, &pos, max_size, "\n");
    }
    buffer[pos] = '\0';
    *size = pos;
    return 0;
}

static int proc_list(fs_file_info_t** files, int* count) {
    memset(proc_entries, 0, sizeof(proc_entries));
    strcpy(proc_entries[0].name, "processes");
    proc_entries[0].used = 1;
    proc_entries[0].size = 0;
    strcpy(proc_entries[1].name, "net");
    proc_entries[1].used = 1;
    proc_entries[1].is_directory = 1;
    *files = proc_entries;
    *count = 2;
    return 0;
}

static const char* proc_cwd(void) { return "/proc"; }

const vfs_ops_t proc_ops = {
    "procfs",
    readonly_fail, proc_read, path_fail, proc_list,
    path_fail, path_fail, chdir_fail, proc_cwd, ramfs_disk_info,
    0, 0, 0, 0, 0
};
