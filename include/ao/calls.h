#ifndef AO_CALLS_H
#define AO_CALLS_H

/* What the kernel and the programs must agree on. The integer types come from whoever includes it. */

/* The numbers of the system calls */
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
#define SYS_WINDOW_TITLE 55
#define SYS_CLIP_SET    56
#define SYS_CLIP_GET    57
#define SYS_SBRK        58      /* 39 until it returned an address: older programs get -1 */
#define SYS_MMAP        59
#define SYS_MUNMAP      60
#define SYS_PIPE        61
#define SYS_SPAWN_WITH  62
#define SYS_THREAD_START 63
#define SYS_THREAD_EXIT 64
#define SYS_THREAD_JOIN 65
#define SYS_WAIT_WORD   66
#define SYS_WAKE_WORD   67
#define SYS_SHARED      68
#define SYS_RENAME      69
#define SYS_DISK        70
#define SYS_PROCESSES   71
#define SYS_END_PROCESS 72
#define SYS_TIME        73
#define SYS_BEEP        74
#define SYS_DARK        75
#define SYS_LOOKUP      76
#define SYS_CONNECTHOST 77
#define SYS_SENDTOADDR  78
#define SYS_RECVFROMADDR 79
#define SYS_CONNECTSTART 80
#define SYS_SOCKOPTION  81
#define SYS_POLL        82
#define SYS_SOUND       83
#define SYS_VOLUME      84
#define SYS_READNAMES   85      /* like SYS_READDIR, with whole names */
#define SYS_DESKTOP     86      /* only for the desktop: desktop.h */
#define SYS_INSTALL     87      /* install.h */

#define AO_FOREVER      0xFFFFFFFFu     /* instead of a number of ticks */

/* SYS_SOCKOPTION options (rcx) */
#define AO_RECV_TIMEOUT 1
#define AO_SEND_TIMEOUT 2

/* SYS_POLL reads sock and want, and fills in ready */
#define AO_POLL_IN      1
#define AO_POLL_OUT     2
#define AO_POLL_ERR     4
#define AO_POLL_MAX     64
typedef struct {
    int32_t sock;
    uint16_t want, ready;
} ao_poll_t;

/* SYS_OPEN flags (rcx) */
#define AO_O_READ       0
#define AO_O_WRITE      1       /* create or empty the file */
#define AO_O_APPEND     2       /* create if missing, write at the end */

/* SYS_READNAMES fills this in */
typedef struct {
    char name[256];
    uint32_t size;
    uint32_t is_dir;
} ao_dirent_t;

/* and SYS_READDIR this, for programs from before there were letters of two bytes */
typedef struct {
    char name[64];              /* cut off at 63 bytes */
    uint32_t size;
    uint32_t is_dir;
} ao_short_dirent_t;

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

/* SYS_PROCESSES fills these in: one for each program that runs, and one for the computer */
typedef struct {
    uint64_t cpu;               /* time on the processors, in the units of ao_usage_t.now */
    uint32_t pid;
    uint32_t memory_kb;         /* its own: code, variables, stacks, heap and mappings */
    uint32_t system;            /* 1: a part of the kernel, which cannot be ended */
    char name[32];
} ao_process_t;

typedef struct {
    uint64_t now;               /* the time of all processors together */
    uint32_t memory_kb, free_kb;
} ao_usage_t;

/* SYS_TIME fills this in */
typedef struct {
    uint8_t second, minute, hour, day, month;   /* month 1..12 */
    uint16_t year;
    uint8_t weekday;                            /* as the clock chip has it: often wrong */
} ao_time_t;

#define AO_MOUSE_LEFT   1
#define AO_MOUSE_RIGHT  2
#define AO_MOUSE_MIDDLE 4

#endif
