#ifndef AO_PROCESS_H
#define AO_PROCESS_H

/* The program itself, its children, signals and arguments */

#include "ao/base.h"

// Process
static inline void ao_exit(int code) {
    syscall(SYS_EXIT, (uint64_t)code, 0, 0);
}

/* Waits for a child (pid -1 = any): the pid that ended, its exit code in
 * *status (128 + signal when killed); 0 = still running (options 1); -1 = no
 * such child. */
static inline int ao_waitpid(int pid, int* status, int options) {
    return syscall(SYS_WAITPID, (uint64_t)pid, (uintptr_t)status, (uint64_t)options);
}

static inline void ao_sleep_ticks(uint64_t ticks) {
    syscall(SYS_SLEEP, ticks, 0, 0);
}

// System
static inline int ao_uptime(void) {
    return syscall(SYS_UPTIME, 0, 0, 0);
}

/* The date and time of the computer's clock. */
static inline int ao_time(ao_time_t* out) { return syscall(SYS_TIME, (uintptr_t)out, 0, 0); }

/* A tone of 20..20000 Hz, from the PC speaker if there is no other sound, for at most 100 hundredths of a second. Returns when it is over. */
static inline int ao_beep(int hz, int hundredths) { return syscall(SYS_BEEP, (uint64_t)hz, (uint64_t)hundredths, 0); }

static inline int ao_sysinfo(char* buf, uint32_t maxlen) {
    return syscall(SYS_SYSINFO, (uintptr_t)buf, maxlen, 0);
}

// Children and signals
#define SIGINT       2      // Ctrl+C
#define SIGKILL      9      // cannot be caught
#define SIGUSR1      10
#define SIGUSR2      12
#define SIGTERM      15
#define SIGCHLD      17     // a child ended; ignored unless caught

typedef void (*ao_handler_t)(int sig);
#define SIG_DFL ((ao_handler_t)0)
#define SIG_IGN ((ao_handler_t)1)

/* Starts a program, "file args", as a child; without a folder it is looked for here, then in /bin.
 * Its pid or -1. Double quotes keep a file or an argument with spaces together. */
static inline int ao_spawn(const char* cmdline) {
    return syscall(SYS_SPAWN, (uintptr_t)cmdline, 0, 0);
}

/* A pipe: what is written to ends[1] can be read from ends[0], with ao_fwrite and ao_read. 0 or -1. Reading
 * gives 0 when nothing is left and every program has closed ends[1]: close what you do not use. */
static inline int ao_pipe(int ends[2]) {
    return syscall(SYS_PIPE, (uintptr_t)ends, 0, 0);
}

/* ao_spawn, whose child has these handles of ours as its input (0), output (1) and errors (2); -1: none.
 * With ao_spawn it has our own three. */
static inline int ao_spawn_with(const char* cmdline, int in, int out, int errors) {
    int handles[3] = { in, out, errors };
    return syscall(SYS_SPAWN_WITH, (uintptr_t)cmdline, (uintptr_t)handles, 0);
}

static inline int ao_getpid(void) { return syscall(SYS_GETPID, 0, 0, 0); }
static inline int ao_getppid(void) { return syscall(SYS_GETPPID, 0, 0, 0); }

/* Signals yourself or a child. */
static inline int ao_kill(int pid, int sig) {
    return syscall(SYS_KILL, (uint64_t)pid, (uint64_t)sig, 0);
}

/* The programs that run: how many of them are in out (at most max). usage may be 0. */
static inline int ao_processes(ao_process_t* out, int max, ao_usage_t* usage) {
    return syscall(SYS_PROCESSES, (uintptr_t)out, (uint64_t)max, (uintptr_t)usage);
}

/* Ends any program, not only a child, at once. Only for the program that has the keyboard. 0 or -1. */
static inline int ao_end_process(int pid) {
    return syscall(SYS_END_PROCESS, (uint64_t)pid, 0, 0);
}

/* Where a handler returns to. */
__attribute__((naked, unused)) static void ao_sigreturn(void) {
    __asm__ volatile("mov $29, %eax; int $0x80");   // SYS_SIGRETURN
}

/* The handler runs on the program's stack, one at a time. ao_sleep_ticks,
 * ao_waitpid and ao_accept return early for it. */
static inline int ao_signal(int sig, ao_handler_t handler) {
    return syscall(SYS_SIGNAL, (uint64_t)sig, (uintptr_t)handler, (uintptr_t)ao_sigreturn);
}

// argc/argv - written by shell before execution at 0x00091000
// Layout: [uint64_t argc][uint64_t argv[0]..argv[15]][strings...]
#define AO_ARGV_BASE 0x00091000
#define AO_ARGV_MAX  16

static inline int ao_argc(void) {
    return (int)(*(volatile uint64_t*)AO_ARGV_BASE);
}

static inline const char* ao_argv(int i) {
    if (i < 0 || i >= ao_argc()) return (const char*)0;
    volatile uint64_t* base = (volatile uint64_t*)AO_ARGV_BASE;
    return (const char*)base[1 + i];
}

#endif
