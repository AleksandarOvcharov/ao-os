/* int 0x80: decodes the syscall number. */
#include "syscall_internal.h"
#include "vga.h"
#include "timer.h"

// Syscall numbers - must match ao.h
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

int syscall_dispatch(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    switch (num) {
        case SYS_PRINT: {
            if (!arg1) return 0;
            long slen = user_str_len(arg1);
            if (slen < 0) return -1;
            write_stdout(process_get_current(), (const char*)(uintptr_t)arg1, (uint32_t)slen);
            return 0;
        }

        case SYS_PUTCHAR: {
            char c = (char)arg1;
            write_stdout(process_get_current(), &c, 1);
            return 0;
        }

        case SYS_CLEAR:
            terminal_clear();
            return 0;

        case SYS_GETCHAR: {
            int c = read_stdin_byte(process_get_current());
            return c;
        }

        case SYS_READLINE:
            return sys_readline(arg1, (uint32_t)arg2);

        case SYS_EXIT:
            process_exit((int)arg1);
            /* Never reached */
            return 0;

        case SYS_UPTIME:
            return (int)timer_get_ticks();

        case SYS_SYSINFO:
            return sys_sysinfo(arg1, (uint32_t)arg2);

        case SYS_OPEN:
            return sys_open(arg1);

        case SYS_READ:
            return sys_read((int)arg1, arg2, (uint32_t)arg3);

        case SYS_WRITE: {
            const char* buf = (const char*)(uintptr_t)arg1;
            uint32_t len = (uint32_t)arg2;
            if (!buf) return -1;
            if (len > 0 && !user_buf_ok(arg1, len)) return -1;
            return write_stdout(process_get_current(), buf, len);
        }

        case SYS_CLOSE:
            return sys_close((int)arg1);

        case SYS_SETCOLOR:
            terminal_setcolor((uint8_t)arg1);
            return 0;

        case SYS_WAITPID:
            if (arg2 && !user_out_ok(arg2, sizeof(int))) return -1;
            return process_waitpid(arg1, (int*)(uintptr_t)arg2, (int)arg3);

        case SYS_SLEEP:
            process_sleep_ticks(arg1);
            return 0;

        default:
            return -1;
    }
}

void syscall_init(void) {
    fd_table_init();
}
