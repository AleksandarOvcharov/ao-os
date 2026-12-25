/* SYS_SPAWN, SYS_SPAWN_WITH, SYS_WAITPID and SYS_KILL: a program and its children.
 * SYS_PROCESSES and SYS_END_PROCESS: all of them. */
#include "syscall_internal.h"
#include "ksignal.h"
#include "aob.h"
#include "string.h"
#include "aode.h"
#include "entropy.h"
#include "pmm.h"
#include "smp.h"

#define CMDLINE_MAX 256

/* Starts an .aob program from "file [args]" as a child of the caller; quotes keep a word with spaces together.
 * It has the caller's handles 0, 1 and 2 as its own, or those of the three numbers at handles_addr (-1: none). */
int sys_spawn(uint64_t cmd_addr, uint64_t handles_addr) {
    char cmd[CMDLINE_MAX], name[CMDLINE_MAX];
    if (user_str_copy(cmd, cmd_addr, sizeof cmd) <= 0) return -1;
    const char *rest = cmd, *word;
    int n = next_word(&rest, &word), from[HANDLES_STD] = { 0, 1, 2 }, ok = 1;
    if (n <= 0 || (handles_addr && !user_buf_ok(handles_addr, sizeof from))) return -1;
    if (handles_addr) memcpy(from, (const void*)(uintptr_t)handles_addr, sizeof from);
    memcpy(name, word, (size_t)n);
    name[n] = '\0';

    handle_t stdio[HANDLES_STD];
    for (int i = 0; i < HANDLES_STD; i++) {
        stdio[i] = handle_use(process_get_current(), from[i]);
        ok &= !handles_addr || from[i] == -1 || stdio[i].kind != HANDLE_FREE;
    }
    int pid = ok ? aob_start(name, cmd, stdio) : -1;
    for (int i = 0; i < HANDLES_STD; i++) handle_drop(stdio[i]);
    return pid;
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
    if (max < 0 || max > MAX_PROCESSES) max = MAX_PROCESSES;
    if (!user_out_ok(out_addr, (uint64_t)max * sizeof(ao_process_t))) return -1;
    if (usage_addr && !user_out_ok(usage_addr, sizeof(ao_usage_t))) return -1;
    ao_process_t* out = (ao_process_t*)(uintptr_t)out_addr;
    uint64_t flags = arch_irq_save();
    process_t* list;
    int all = process_list(&list), n = 0;
    process_charge();
    ao_usage_t usage = { arch_cycles() * (uint64_t)cpu_count, (uint32_t)(pmm_get_total_pages() * 4), (uint32_t)(pmm_get_free_pages() * 4) };
    for (int i = 0; i < all && n < max; i++) {
        process_t* p = &list[i];
        if (p->state == PROC_UNUSED || p->state == PROC_TERMINATED || p->program != p) continue;
        ao_process_t it = { p->cpu_time, (uint32_t)p->pid, p->page_count * 4, !p->is_user, "" };
        memcpy(it.name, p->name, sizeof it.name);
        memcpy(&out[n++], &it, sizeof it);
    }
    if (usage_addr) memcpy((void*)(uintptr_t)usage_addr, &usage, sizeof usage);
    arch_irq_restore(flags);
    return n;
}

/* The person at the keyboard may end every program; one in the background may only signal its children (SYS_KILL). */
int sys_end_process(int pid) {
    process_t* target = pid > 0 ? process_get((uint64_t)pid) : 0;
    if (aode_has_window() ? !aode_has_keys() : !process_is_foreground(process_get_current()->pid)) return -1;
    if (!target || !target->is_user || target->state == PROC_TERMINATED || !process_may_end(target)) return -1;
    signal_post(target, SIGKILL);
    return 0;
}
