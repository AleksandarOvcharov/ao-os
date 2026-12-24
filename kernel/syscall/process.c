/* SYS_SPAWN, SYS_WAITPID and SYS_KILL: a program and its children. SYS_PROCESSES and SYS_END_PROCESS: all of them. */
#include "syscall_internal.h"
#include "ksignal.h"
#include "aob.h"
#include "string.h"
#include "aode.h"
#include "entropy.h"
#include "pmm.h"

#define CMDLINE_MAX 256

/* Starts an .aob program from "file [args]" as a child of the caller. */
int sys_spawn(uint64_t cmd_addr) {
    if (!cmd_addr) return -1;
    long len = user_str_len(cmd_addr);
    if (len <= 0 || len >= CMDLINE_MAX) return -1;
    char cmd[CMDLINE_MAX], name[CMDLINE_MAX];
    memcpy(cmd, (const void*)(uintptr_t)cmd_addr, (size_t)len + 1);
    int n = 0;
    while (cmd[n] && cmd[n] != ' ') { name[n] = cmd[n]; n++; }
    name[n] = '\0';
    return aob_start(name, cmd, -1, -1);
}

int sys_waitpid(int pid, uint64_t status_addr, int options) {
    if (status_addr && !user_out_ok(status_addr, sizeof(int))) return -1;
    uint64_t target = pid == -1 ? (uint64_t)-1 : (uint64_t)pid;
    return process_waitpid(target, (int*)(uintptr_t)status_addr, options);
}

/* A program may signal itself and its children. Signal 0 only asks. */
int sys_kill(int pid, int sig) {
    process_t* self = process_get_current();
    process_t* target = pid > 0 ? process_get((uint64_t)pid) : 0;
    if (!target || (target != self && target->parent_pid != self->pid)) return -1;
    if (sig < 0 || sig >= SIG_MAX) return -1;
    if (sig) signal_post(target, sig);
    return 0;
}

int sys_processes(uint64_t out_addr, int max, uint64_t usage_addr) {
    if (max < 0 || max > 4096 || !user_out_ok(out_addr, (uint64_t)max * sizeof(ao_process_t))) return -1;
    if (usage_addr && !user_out_ok(usage_addr, sizeof(ao_usage_t))) return -1;
    ao_process_t* out = (ao_process_t*)(uintptr_t)out_addr;
    uint64_t flags = arch_irq_save();
    process_t* list;
    uint64_t now = process_clock();
    int all = process_list(&list), n = 0;
    for (int i = 0; i < all && n < max; i++) {
        if (list[i].state == PROC_UNUSED || list[i].state == PROC_TERMINATED) continue;
        out[n].cpu = list[i].cpu_time;
        out[n].pid = (uint32_t)list[i].pid;
        out[n].memory_kb = (uint32_t)list[i].user_page_count * 4;
        out[n].system = !list[i].is_user;
        memcpy(out[n++].name, list[i].name, sizeof out->name);
    }
    if (usage_addr) {
        ao_usage_t* usage = (ao_usage_t*)(uintptr_t)usage_addr;
        usage->now = now;
        usage->memory_kb = (uint32_t)(pmm_get_total_pages() * 4);
        usage->free_kb = (uint32_t)(pmm_get_free_pages() * 4);
    }
    arch_irq_restore(flags);
    return n;
}

/* The person at the keyboard may end every program; one in the background may only signal its children (SYS_KILL). */
int sys_end_process(int pid) {
    process_t* self = process_get_current();
    process_t* target = pid > 0 ? process_get((uint64_t)pid) : 0;
    if (aode_has_window() ? !aode_has_keys() : !process_is_foreground(self->pid)) return -1;
    if (!target || !target->is_user || target->state == PROC_TERMINATED) return -1;
    signal_post(target, SIGKILL);
    return 0;
}
