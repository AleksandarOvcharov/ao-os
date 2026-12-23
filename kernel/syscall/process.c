/* SYS_SPAWN, SYS_WAITPID and SYS_KILL: a program and its children. */
#include "syscall_internal.h"
#include "ksignal.h"
#include "aob.h"
#include "string.h"

#define CMDLINE_MAX 256

/* Starts an .aob program from "file [args]" as a child of the caller; quotes keep a word with spaces together. */
int sys_spawn(uint64_t cmd_addr) {
    if (!cmd_addr) return -1;
    long len = user_str_len(cmd_addr);
    if (len <= 0 || len >= CMDLINE_MAX) return -1;
    char cmd[CMDLINE_MAX], name[CMDLINE_MAX];
    memcpy(cmd, (const void*)(uintptr_t)cmd_addr, (size_t)len + 1);
    const char *rest = cmd, *word;
    int n = next_word(&rest, &word);
    if (n <= 0) return -1;
    memcpy(name, word, (size_t)n);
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
