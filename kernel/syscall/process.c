/* SYS_SPAWN, SYS_SPAWN_WITH, SYS_WAITPID and SYS_KILL: a program and its children. */
#include "syscall_internal.h"
#include "ksignal.h"
#include "aob.h"
#include "string.h"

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
