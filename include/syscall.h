#ifndef SYSCALL_H
#define SYSCALL_H

#include <stdint.h>

// Syscall numbers
#define SYS_PRINT       1
#define SYS_PUTCHAR     2
#define SYS_CLEAR       3
#define SYS_GETCHAR     4
#define SYS_READLINE    5
#define SYS_EXIT        6
#define SYS_UPTIME      7
#define SYS_SYSINFO     8
#define SYS_OPEN        9
#define SYS_READ        10
#define SYS_WRITE       11
#define SYS_CLOSE       12
#define SYS_SETCOLOR    13
#define SYS_WAITPID     14
#define SYS_SLEEP       15
#define SYS_RESOLVE     16
#define SYS_CONNECT     17
#define SYS_LISTEN      18
#define SYS_ACCEPT      19
#define SYS_SEND        20
#define SYS_RECV        21
#define SYS_SOCKCLOSE   22
#define SYS_UDPOPEN     23
#define SYS_SENDTO      24
#define SYS_RECVFROM    25
#define SYS_TLSCONNECT  26
#define SYS_TLSERROR    27
#define SYS_SPAWN       28
#define SYS_SIGRETURN   29
#define SYS_SIGNAL      30
#define SYS_KILL        31
#define SYS_GETPID      32
#define SYS_GETPPID     33
#define SYS_FWRITE      34
#define SYS_SEEK        35
#define SYS_READDIR     36
#define SYS_MKDIR       37
#define SYS_UNLINK      38
#define SYS_SBRK        39
#define SYS_CHDIR       40
#define SYS_GETCWD      41
#define SYS_GETKEY      42
#define SYS_GFX_INFO    43
#define SYS_GFX_FILL    44
#define SYS_GFX_TEXT    45
#define SYS_GFX_BLIT    46
#define SYS_MOUSE       47
#define SYS_MOUSE_EVENT 48
#define SYS_TERM_SIZE   49
#define SYS_PUT_CELL    50
#define SYS_WINDOW      51
#define SYS_WINDOW_SIZE 52
#define SYS_RMDIR       53
#define SYS_WRITE_FILE  54
#define SYS_CLIP_SET    55
#define SYS_CLIP_GET    56
#define SYS_RENAME      57
#define SYS_PROCESSES   58
#define SYS_END_PROCESS 59
#define SYS_DISK        60
#define SYS_TIME        61
#define SYS_BEEP        62
#define SYS_DARK        63

/* SYS_OPEN flags (rcx) */
#define AO_O_READ       0
#define AO_O_WRITE      1       /* create or empty the file */
#define AO_O_APPEND     2       /* create if missing, write at the end */

/* SYS_READDIR fills this in */
typedef struct {
    char name[64];              /* cut off at 63 characters */
    uint32_t size;
    uint32_t is_dir;
} ao_dirent_t;

/* SYS_GFX_INFO and SYS_MOUSE fill these in */
typedef struct {
    int32_t width;
    int32_t height;
} ao_screen_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t buttons;            /* AO_MOUSE_LEFT | AO_MOUSE_RIGHT | AO_MOUSE_MIDDLE */
} ao_mouse_t;

#define AO_MOUSE_LEFT   1
#define AO_MOUSE_RIGHT  2
#define AO_MOUSE_MIDDLE 4

/* A process, for SYS_PROCESSES. */
typedef struct {
    uint64_t cpu;               /* time on the processor, in the units of ao_usage_t.now */
    uint32_t pid;
    uint32_t memory_kb;         /* its own: code, stack and heap */
    uint32_t system;            /* 1: a part of the kernel, which cannot be ended */
    char name[32];
} ao_process_t;

typedef struct {
    uint64_t now;
    uint32_t memory_kb, free_kb;        /* the computer's */
} ao_usage_t;

void syscall_init(void);
int  syscall_dispatch(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3);

/* Releases every open file descriptor owned by pid. Called once a process
 * is fully torn down (process_cleanup in process.c) so a dead process's
 * fds don't sit leaked forever, now that fds are owned per-process instead
 * of being a free-for-all any process could read/close. */
void syscall_close_process_fds(uint64_t pid);

#endif
