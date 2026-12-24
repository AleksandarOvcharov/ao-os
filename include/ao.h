#ifndef AO_H
#define AO_H

// AO-OS User Program API
// Uses int 0x80 syscalls: rax=num, rbx=arg1, rcx=arg2, rdx=arg3

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned long uint64_t;
typedef int int32_t;
typedef unsigned long size_t;
typedef unsigned long uintptr_t;

// Syscall numbers (must match kernel/syscall.c)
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

/* SYS_MOUSE_EVENT fills this in */
typedef struct {
    int32_t type;               /* AO_MOUSE_MOVED, AO_MOUSE_PRESSED or AO_MOUSE_RELEASED */
    int32_t x, y;               /* pixels */
    int32_t col, row;           /* the text cell under the pointer */
    int32_t buttons;            /* held after this event */
    int32_t button;             /* pressed/released: which one */
} ao_mouse_event_t;

#define AO_MOUSE_MOVED    1
#define AO_MOUSE_PRESSED  2
#define AO_MOUSE_RELEASED 3
#define AO_MOUSE_WHEEL    4     /* button: 1 down, -1 up */

/* Keys without a character, from ao_getchar() and ao_getkey() */
#define AO_KEY_UP       0x80
#define AO_KEY_DOWN     0x81
#define AO_KEY_LEFT     0x82
#define AO_KEY_RIGHT    0x83
#define AO_KEY_PAGEUP   0x84
#define AO_KEY_PAGEDOWN 0x85
#define AO_KEY_HOME     0x89
#define AO_KEY_END      0x8A
#define AO_KEY_DELETE   0x8B
#define AO_KEY_SHIFT    0x10    /* added to the keys above except Delete while Shift is held, in a window */

#define AO_MOUSE_LEFT   1
#define AO_MOUSE_RIGHT  2
#define AO_MOUSE_MIDDLE 4

// Colors
enum vga_color {
    COLOR_BLACK = 0,
    COLOR_BLUE = 1,
    COLOR_GREEN = 2,
    COLOR_CYAN = 3,
    COLOR_RED = 4,
    COLOR_MAGENTA = 5,
    COLOR_BROWN = 6,
    COLOR_LIGHT_GREY = 7,
    COLOR_DARK_GREY = 8,
    COLOR_LIGHT_BLUE = 9,
    COLOR_LIGHT_GREEN = 10,
    COLOR_LIGHT_CYAN = 11,
    COLOR_LIGHT_RED = 12,
    COLOR_LIGHT_MAGENTA = 13,
    COLOR_YELLOW = 14,
    COLOR_WHITE = 15,
};

// Raw syscall: rax=num, rbx=arg1, rcx=arg2, rdx=arg3, returns rax
static inline int syscall(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    int ret;
    __asm__ volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(num), "b"(arg1), "c"(arg2), "d"(arg3)
        : "memory"
    );
    return ret;
}

// Console
static inline void ao_print(const char* str) {
    syscall(SYS_PRINT, (uintptr_t)str, 0, 0);
}

static inline void ao_putchar(char c) {
    syscall(SYS_PUTCHAR, (uint64_t)c, 0, 0);
}

static inline void ao_clear(void) {
    syscall(SYS_CLEAR, 0, 0, 0);
}

static inline void ao_println(const char* str) {
    ao_print(str);
    ao_putchar('\n');
}

static inline void ao_setcolor(enum vga_color fg, enum vga_color bg) {
    syscall(SYS_SETCOLOR, (uint64_t)((int)fg | ((int)bg << 4)), 0, 0);
}

// Keyboard
static inline int ao_getchar(void) {
    return syscall(SYS_GETCHAR, 0, 0, 0);
}

static inline int ao_readline(char* buf, uint32_t maxlen) {
    return syscall(SYS_READLINE, (uintptr_t)buf, maxlen, 0);
}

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

static inline int ao_sysinfo(char* buf, uint32_t maxlen) {
    return syscall(SYS_SYSINFO, (uintptr_t)buf, maxlen, 0);
}

// Files
static inline int ao_open(const char* name) {
    return syscall(SYS_OPEN, (uintptr_t)name, 0, 0);
}

static inline int ao_read(int fd, char* buf, uint32_t len) {
    return syscall(SYS_READ, (uint64_t)fd, (uintptr_t)buf, len);
}

/* ao_open() reads; this one takes AO_O_READ, AO_O_WRITE or AO_O_APPEND. */
static inline int ao_open_mode(const char* name, uint32_t flags) {
    return syscall(SYS_OPEN, (uintptr_t)name, flags, 0);
}

/* Writes at the file's position (AO_O_APPEND: at the end), replacing or adding bytes; len, or -1. */
static inline int ao_fwrite(int fd, const char* buf, uint32_t len) {
    return syscall(SYS_FWRITE, (uint64_t)fd, (uintptr_t)buf, len);
}

/* Makes data the whole contents of a file. 0, or -1: then a file that was there is as it was. */
static inline int ao_write_file(const char* name, const void* data, uint32_t len) {
    return syscall(SYS_WRITE_FILE, (uintptr_t)name, (uintptr_t)data, len);
}

/* Moves the read or write position: whence 0 = from the start, 1 = from here,
 * 2 = from the end. Returns the new position. A write cannot start past the end. */
static inline int ao_seek(int fd, long offset, int whence) {
    return syscall(SYS_SEEK, (uint64_t)fd, (uint64_t)offset, (uint64_t)whence);
}

/* Entries index... of the current directory, up to count (at most 64) at once:
 * how many were filled in, 0 past the end. One call per batch is much faster
 * than one per entry on a big directory. */
static inline int ao_readdir_n(uint32_t index, ao_dirent_t* out, uint32_t count) {
    return syscall(SYS_READDIR, index, (uintptr_t)out, count);
}

static inline int ao_readdir(uint32_t index, ao_dirent_t* out) {
    return ao_readdir_n(index, out, 1);
}

static inline int ao_mkdir(const char* name) {
    return syscall(SYS_MKDIR, (uintptr_t)name, 0, 0);
}

/* Deletes an empty folder. */
typedef struct {
    uint8_t second, minute, hour, day, month;   /* month 1..12 */
    uint16_t year;
    uint8_t weekday;                            /* as the clock chip has it: often wrong */
} ao_time_t;

/* The date and time of the computer's clock. */
static inline int ao_time(ao_time_t* out) { return syscall(SYS_TIME, (uintptr_t)out, 0, 0); }

/* A tone of 20..20000 Hz from the PC speaker, for at most 100 hundredths of a second. Returns when it is over. */
static inline int ao_beep(int hz, int hundredths) { return syscall(SYS_BEEP, (uint64_t)hz, (uint64_t)hundredths, 0); }

/* 1 if the settings ask for dark windows. */
static inline int ao_dark(void) { return syscall(SYS_DARK, 0, 0, 0); }

/* The disk's size and what is free, in KB. A live system has its files in memory: both are 0 then. */
static inline int ao_disk(uint32_t* total_kb, uint32_t* free_kb) {
    return syscall(SYS_DISK, (uintptr_t)total_kb, (uintptr_t)free_kb, 0);
}

/* Gives a file or folder a new name in the folder it is in; -1 if there is one with that name. */
static inline int ao_rename(const char* path, const char* name) {
    return syscall(SYS_RENAME, (uintptr_t)path, (uintptr_t)name, 0);
}

static inline int ao_rmdir(const char* name) {
    return syscall(SYS_RMDIR, (uintptr_t)name, 0, 0);
}

static inline int ao_unlink(const char* name) {
    return syscall(SYS_UNLINK, (uintptr_t)name, 0, 0);
}

/* Moves the end of the heap by delta bytes (heap: a little under 4 MiB, from
 * 0x80000000) and returns where it was before, or (void*)-1. Memory above a
 * lowered end is given back. */
static inline void* ao_sbrk(long delta) {
    int old = syscall(SYS_SBRK, (uint64_t)delta, 0, 0);
    return old == -1 ? (void*)-1 : (void*)(0x80000000UL + (unsigned)old);
}

/* This program's own current directory (it starts as the parent's). */
static inline int ao_chdir(const char* name) {
    return syscall(SYS_CHDIR, (uintptr_t)name, 0, 0);
}

static inline int ao_getcwd(char* buf, uint32_t len) {
    return syscall(SYS_GETCWD, (uintptr_t)buf, len, 0);
}

// Keyboard without waiting: the next key, or 0 if none has been pressed.
static inline int ao_getkey(void) {
    return syscall(SYS_GETKEY, 0, 0, 0);
}

// Graphics: pixels on the screen, colors 0x00RRGGBB (AO_RGB(r, g, b)).
// The terminal is redrawn when the program ends.
#define AO_RGB(r, g, b) ((uint32_t)(((r) & 0xFF) << 16 | ((g) & 0xFF) << 8 | ((b) & 0xFF)))

/* The screen size in pixels. -1 in text mode, where there is nothing to draw on. */
static inline int ao_screen(ao_screen_t* out) {
    return syscall(SYS_GFX_INFO, (uintptr_t)out, 0, 0);
}

static inline uint64_t ao_xy(int a, int b) {
    return (uint64_t)(uint32_t)a | (uint64_t)(uint32_t)b << 32;
}

static inline int ao_fill_rect(int x, int y, int w, int h, uint32_t rgb) {
    return syscall(SYS_GFX_FILL, ao_xy(x, y), ao_xy(w, h), rgb);
}

static inline int ao_draw_pixel(int x, int y, uint32_t rgb) {
    return ao_fill_rect(x, y, 1, 1, rgb);
}

/* Text in the 8x16 font; each character is 8 pixels wide. */
static inline int ao_draw_text(int x, int y, const char* s, uint32_t fg, uint32_t bg) {
    return syscall(SYS_GFX_TEXT, ao_xy(x, y), (uintptr_t)s, ao_xy((int)fg, (int)bg));
}

/* w*h pixels, row after row. */
static inline int ao_blit(int x, int y, int w, int h, const uint32_t* pixels) {
    return syscall(SYS_GFX_BLIT, ao_xy(x, y), ao_xy(w, h), (uintptr_t)pixels);
}

/* The next thing the mouse did (moves are folded together). 1 and the event, or 0 if
 * nothing happened since the last call. Only the program that has the keyboard gets them. */
static inline int ao_mouse_event(ao_mouse_event_t* out) {
    return syscall(SYS_MOUSE_EVENT, (uintptr_t)out, 0, 0);
}

/* The text screen: its size, and one character at a place. color: foreground | background << 4
 * (the VGA colors). Cells stay until something is printed over them. */
static inline void ao_term_size(int* cols, int* rows) {
    int v = syscall(SYS_TERM_SIZE, 0, 0, 0);
    *cols = v >> 16;
    *rows = v & 0xFFFF;
}

static inline void ao_put_cell(int row, int col, char c, uint8_t color) {
    syscall(SYS_PUT_CELL, (uint64_t)row, (uint64_t)col, (uint8_t)c | (uint32_t)color << 8);
}

/* The clipboard, for every program: text in the letters of letters.h. */
#define AO_CLIP_MAX 65536

/* 0, or -1: longer than AO_CLIP_MAX. */
static inline int ao_clip_set(const char* text, uint32_t len) {
    return syscall(SYS_CLIP_SET, (uintptr_t)text, len, 0);
}

/* Up to max bytes of it, without a '\0' at the end. How many. */
static inline int ao_clip_get(char* out, uint32_t max) {
    return syscall(SYS_CLIP_GET, (uintptr_t)out, max, 0);
}

/* A window of w*h pixels on the desktop (AODE); one per program. After this ao_screen,
 * the drawing calls, keys and mouse events are about the window: (0, 0) is its corner.
 * -1 without the desktop: then the same calls have the whole screen. Closing the
 * window sends SIGTERM, which ends the program unless it catches it. */
static inline int ao_window(const char* title, int w, int h) {
    return syscall(SYS_WINDOW, (uintptr_t)title, (uint64_t)w, (uint64_t)h);
}

/* The window's size now: the user may change it, and then all must be drawn again. -1 without a window. */
static inline int ao_window_size(int* w, int* h) {
    int v = syscall(SYS_WINDOW_SIZE, 0, 0, 0);
    if (v < 0) return -1;
    *w = v >> 16;
    *h = v & 0xFFFF;
    return 0;
}

static inline int ao_mouse(ao_mouse_t* out) {
    return syscall(SYS_MOUSE, (uintptr_t)out, 0, 0);
}

static inline int ao_write(const char* buf, uint32_t len) {
    return syscall(SYS_WRITE, (uintptr_t)buf, len, 0);
}

static inline int ao_close(int fd) {
    return syscall(SYS_CLOSE, (uint64_t)fd, 0, 0);
}

// Network (TCP). Sockets are closed automatically when the program ends.
#define AO_NET_ERR      (-1)
#define AO_NET_TIMEOUT  (-2)    /* ao_accept, or ao_recv after 10 s of silence */

/* IPv4 address of a name or a dotted quad. 0 = ok. */
static inline int ao_resolve(const char* name, uint32_t* ip) {
    return syscall(SYS_RESOLVE, (uintptr_t)name, (uintptr_t)ip, 0);
}

/* A socket, or a negative error. */
static inline int ao_connect(uint32_t ip, uint16_t port) {
    return syscall(SYS_CONNECT, ip, port, 0);
}

static inline int ao_listen(uint16_t port) {
    return syscall(SYS_LISTEN, port, 0, 0);
}

/* The next connection on a listening socket. timeout_ticks (100 per second)
 * 0 = wait forever. */
static inline int ao_accept(int sock, uint32_t timeout_ticks) {
    return syscall(SYS_ACCEPT, (uint64_t)sock, timeout_ticks, 0);
}

/* Blocks until the peer has acknowledged the data; returns the bytes sent. */
static inline int ao_send(int sock, const void* data, uint32_t len) {
    return syscall(SYS_SEND, (uint64_t)sock, (uintptr_t)data, len);
}

/* >0 bytes received, 0 = the peer closed, negative = error or timeout. */
static inline int ao_recv(int sock, void* buf, uint32_t len) {
    return syscall(SYS_RECV, (uint64_t)sock, (uintptr_t)buf, len);
}

static inline int ao_sockclose(int sock) {
    return syscall(SYS_SOCKCLOSE, (uint64_t)sock, 0, 0);
}

// UDP. Datagrams of up to 1472 bytes.
typedef struct {
    uint32_t ip;
    uint16_t port;
    uint16_t len;           // bytes to send, or the room in data
    void* data;
} ao_udp_msg_t;

/* A socket bound to port (0 = any free one), or a negative error. */
static inline int ao_udp_open(uint16_t port) {
    return syscall(SYS_UDPOPEN, port, 0, 0);
}

static inline int ao_sendto(int sock, uint32_t ip, uint16_t port, const void* data, uint16_t len) {
    ao_udp_msg_t msg = { ip, port, len, (void*)data };
    return syscall(SYS_SENDTO, (uint64_t)sock, (uintptr_t)&msg, 0);
}

/* Bytes received and who sent them, AO_NET_TIMEOUT after 10 s, or AO_NET_ERR. */
static inline int ao_recvfrom(int sock, void* buf, uint16_t max, uint32_t* ip, uint16_t* port) {
    ao_udp_msg_t msg = { 0, 0, max, buf };
    int n = syscall(SYS_RECVFROM, (uint64_t)sock, (uintptr_t)&msg, 0);
    if (n > 0 && ip) *ip = msg.ip;
    if (n > 0 && port) *port = msg.port;
    return n;
}

/* TLS 1.3 / 1.2 with the certificate checked. The socket works with ao_send,
 * ao_recv and ao_sockclose. At most 4 TLS connections exist, system wide. */
static inline int ao_tls_connect(const char* host, uint16_t port) {
    return syscall(SYS_TLSCONNECT, (uintptr_t)host, port, 0);
}

static inline int ao_tls_error(char* buf, uint32_t len) {
    return syscall(SYS_TLSERROR, (uintptr_t)buf, len, 0);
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

/* Starts a program, "file.aob args", as a child. Its pid or -1. */
static inline int ao_spawn(const char* cmdline) {
    return syscall(SYS_SPAWN, (uintptr_t)cmdline, 0, 0);
}

static inline int ao_getpid(void) { return syscall(SYS_GETPID, 0, 0, 0); }
static inline int ao_getppid(void) { return syscall(SYS_GETPPID, 0, 0, 0); }

/* A process, for ao_processes(). */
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

/* What is running: how many of them are in out (at most max). usage may be 0. */
static inline int ao_processes(ao_process_t* out, int max, ao_usage_t* usage) {
    return syscall(SYS_PROCESSES, (uintptr_t)out, (uint64_t)max, (uintptr_t)usage);
}

/* Ends any program, not only a child, at once. Only for the program that has the keyboard. 0 or -1. */
static inline int ao_end_process(int pid) {
    return syscall(SYS_END_PROCESS, (uint64_t)pid, 0, 0);
}

/* Signals yourself or a child. */
static inline int ao_kill(int pid, int sig) {
    return syscall(SYS_KILL, (uint64_t)pid, (uint64_t)sig, 0);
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

// String length
static inline size_t ao_strlen(const char* str) {
    size_t len = 0;
    while (str[len]) len++;
    return len;
}

// String copy
static inline void ao_strcpy(char* dest, const char* src) {
    while (*src) {
        *dest++ = *src++;
    }
    *dest = '\0';
}

// String compare
static inline int ao_strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(unsigned char*)s1 - *(unsigned char*)s2;
}

// Memory set
static inline void ao_memset(void* ptr, int value, size_t num) {
    unsigned char* p = (unsigned char*)ptr;
    while (num--) {
        *p++ = (unsigned char)value;
    }
}

// Memory copy
static inline void ao_memcpy(void* dest, const void* src, size_t num) {
    unsigned char* d = (unsigned char*)dest;
    const unsigned char* s = (const unsigned char*)src;
    while (num--) {
        *d++ = *s++;
    }
}

// Integer to string
static inline void ao_itoa(int value, char* str) {
    int i = 0;
    int is_negative = 0;

    if (value < 0) {
        is_negative = 1;
        value = -value;
    }

    if (value == 0) {
        str[i++] = '0';
    } else {
        char temp[12];
        int j = 0;
        while (value > 0) {
            temp[j++] = '0' + (value % 10);
            value /= 10;
        }
        if (is_negative) {
            str[i++] = '-';
        }
        while (j > 0) {
            str[i++] = temp[--j];
        }
    }
    str[i] = '\0';
}

// Print integer
static inline void ao_printint(int value) {
    char buffer[12];
    ao_itoa(value, buffer);
    ao_print(buffer);
}

// Delay (busy wait)
static inline void ao_delay(uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        __asm__ volatile("nop");
    }
}

#endif
