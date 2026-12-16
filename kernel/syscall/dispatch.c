/* int 0x80: decodes the syscall number. */
#include "syscall_internal.h"
#include "vga.h"
#include "timer.h"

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
            sys_net_exit();         /* while there is still time to close politely */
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

        case SYS_RESOLVE:
            return sys_resolve(arg1, arg2);

        case SYS_CONNECT:
            return sys_connect((uint32_t)arg1, (uint32_t)arg2);

        case SYS_LISTEN:
            return sys_listen((uint32_t)arg1);

        case SYS_ACCEPT:
            return sys_accept((int)arg1, (uint32_t)arg2);

        case SYS_SEND:
            return sys_send((int)arg1, arg2, (uint32_t)arg3);

        case SYS_RECV:
            return sys_recv((int)arg1, arg2, (uint32_t)arg3);

        case SYS_SOCKCLOSE:
            return sys_sockclose((int)arg1);

        case SYS_UDPOPEN:
            return sys_udpopen((uint32_t)arg1);

        case SYS_SENDTO:
            return sys_sendto((int)arg1, arg2);

        case SYS_RECVFROM:
            return sys_recvfrom((int)arg1, arg2);

        case SYS_TLSCONNECT:
            return sys_tlsconnect(arg1, (uint32_t)arg2);

        case SYS_TLSERROR:
            return sys_tlserror(arg1, (uint32_t)arg2);

        default:
            return -1;
    }
}

void syscall_init(void) {
    fd_table_init();
}
