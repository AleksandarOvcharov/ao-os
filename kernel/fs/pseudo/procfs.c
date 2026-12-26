/* /proc: processes and network state. */
#include "../fs_internal.h"
#include "smp.h"

static fs_file_info_t proc_entries[3];
static int in_net;                  /* the current directory: /proc/net, or /proc */

static void append_str(char* b, uint32_t* p, uint32_t max, const char* s) {
    while (*s && *p + 1 < max) b[(*p)++] = *s++;
}

static void append_u64(char* b, uint32_t* p, uint32_t max, uint64_t v) {
    char tmp[24]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < (int)sizeof(tmp)) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0 && *p + 1 < max) b[(*p)++] = tmp[--n];
}

static int read_net(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    if (strcmp(path, "arp") == 0) return net_format_arp_cache(buffer, size, max_size);
    if (strcmp(path, "dev") == 0) return net_format_device_stats(buffer, size, max_size);
    return strcmp(path, "udp") == 0 ? net_format_udp(buffer, size, max_size) : -1;
}

static int proc_read(const char* path, char* buffer, uint32_t* size, uint32_t max_size) {
    if (!path) return -1;
    if (max_size == 0) return -1;
    if (in_net) {
        common_lock();
        int r = read_net(path, buffer, size, max_size);
        common_unlock();
        return r;
    }
    uint32_t pos = 0;
    if (strcmp(path, "cpus") == 0) {
        append_str(buffer, &pos, max_size, "CPU BUSY NOW\n");
        for (int i = 0; i < cpu_count; i++) {
            append_u64(buffer, &pos, max_size, (uint64_t)i);
            append_str(buffer, &pos, max_size, " ");
            append_u64(buffer, &pos, max_size, cpus[i].busy);
            append_str(buffer, &pos, max_size, " ");
            append_str(buffer, &pos, max_size, cpus[i].current->name);
            append_str(buffer, &pos, max_size, "\n");
        }
        buffer[pos] = '\0';
        *size = pos;
        return 0;
    }
    if (strcmp(path, "processes") != 0) return -1;
    process_t* list = 0;
    int count = process_list(&list);
    append_str(buffer, &pos, max_size, "PID STATE NAME\n");
    uint64_t flags = process_table_lock();
    for (int i = 0; i < count; i++) {
        if (!process_there(&list[i])) continue;
        append_u64(buffer, &pos, max_size, list[i].pid);
        append_str(buffer, &pos, max_size, " ");
        append_str(buffer, &pos, max_size, process_state_name(list[i].state));
        append_str(buffer, &pos, max_size, " ");
        append_str(buffer, &pos, max_size, list[i].name);
        append_str(buffer, &pos, max_size, "\n");
    }
    process_table_unlock(flags);
    buffer[pos] = '\0';
    *size = pos;
    return 0;
}

static int proc_list(fs_file_info_t** files, int* count) {
    static const char* const names[2][3] = { { "processes", "net", "cpus" }, { "arp", "dev", "udp" } };
    memset(proc_entries, 0, sizeof(proc_entries));
    *count = 3;
    for (int i = 0; i < *count; i++) {
        strcpy(proc_entries[i].name, names[in_net][i]);
        proc_entries[i].used = 1;
    }
    proc_entries[1].is_directory = !in_net;
    *files = proc_entries;
    return 0;
}

static int proc_chdir(const char* path) {
    int net = !in_net && strcmp(path, "net") == 0;
    if (!net && strcmp(path, "/") != 0) return -1;
    in_net = net;
    return 0;
}

static const char* proc_cwd(void) { return in_net ? "/net" : "/"; }

const vfs_ops_t proc_ops = {
    "procfs",
    readonly_fail, proc_read, path_fail, proc_list,
    path_fail, path_fail, proc_chdir, proc_cwd, ramfs_disk_info,
    0, 0, 0, 0, 0, 1, 0, 0
};
