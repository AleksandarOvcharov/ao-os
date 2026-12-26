/* int 0x80: decodes the syscall number. */
#include "syscall_internal.h"
#include "aode.h"
#include "vga.h"
#include "timer.h"
#include "ksignal.h"
#include "smp.h"
#include "thread.h"

/* What is still behind the common lock (smp.h): the screen, the keys, the mouse, the sound, the windows and the clipboard;
 * and the network. The others take the locks of what they use, also when a handle is the terminal. */
static int needs_common(uint64_t num) {
    switch (num) {
        case SYS_CLEAR: case SYS_SETCOLOR: case SYS_TERM_SIZE: case SYS_PUT_CELL: case SYS_GETKEY: case SYS_END_PROCESS:
        case SYS_BEEP: case SYS_SOUND: case SYS_VOLUME: case SYS_DARK: case SYS_MOUSE: case SYS_MOUSE_EVENT:
        case SYS_GFX_INFO: case SYS_GFX_FILL: case SYS_GFX_TEXT: case SYS_GFX_BLIT:
        case SYS_WINDOW: case SYS_WINDOW_SIZE: case SYS_WINDOW_TITLE: case SYS_CLIP_SET: case SYS_CLIP_GET:
        case SYS_RESOLVE: case SYS_LOOKUP: case SYS_CONNECT: case SYS_CONNECTHOST: case SYS_CONNECTSTART: case SYS_TLSCONNECT:
        case SYS_TLSERROR: case SYS_LISTEN: case SYS_ACCEPT: case SYS_SEND: case SYS_RECV: case SYS_SOCKCLOSE: case SYS_UDPOPEN:
        case SYS_SENDTO: case SYS_RECVFROM: case SYS_SENDTOADDR: case SYS_RECVFROMADDR: case SYS_SOCKOPTION: case SYS_POLL:
            return 1;
        default:
            return 0;
    }
}

int64_t syscall_dispatch(uint64_t num, uint64_t arg1, uint64_t arg2, uint64_t arg3) {
    if (!syscall_allowed(num, arg1, arg2)) return -1;
    int waits = num == SYS_ACCEPT || num == SYS_SEND || num == SYS_RECV || num == SYS_SENDTO || num == SYS_RECVFROM ||
                num == SYS_SENDTOADDR || num == SYS_RECVFROMADDR;
    if ((waits || num == SYS_SOCKCLOSE) && net_socket_use((int)arg1, !waits) != 0) return -1;
    switch (num) {
        case SYS_PRINT: {
            if (!arg1) return 0;
            long slen = user_str_len(arg1);
            if (slen < 0) return -1;
            sys_fwrite(1, arg1, (uint32_t)slen);
            return 0;
        }

        case SYS_PUTCHAR: {
            char c = (char)arg1;
            handle_write(process_get_current(), 1, &c, 1);
            return 0;
        }

        case SYS_CLEAR:
            terminal_clear();
            return 0;

        case SYS_GETCHAR: {
            return handle_read_byte(process_get_current());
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
            return sys_open(arg1, (uint32_t)arg2);

        case SYS_READ:
            return sys_read((int)arg1, arg2, (uint32_t)arg3);

        case SYS_WRITE:
            return sys_fwrite(1, arg1, (uint32_t)arg2);

        case SYS_CLOSE:
            return sys_close((int)arg1);

        case SYS_SETCOLOR:
            terminal_setcolor((uint8_t)arg1);
            return 0;

        case SYS_WAITPID:
            return sys_waitpid((int)arg1, arg2, (int)arg3);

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

        case SYS_LOOKUP:
            return sys_lookup(arg1, arg2);

        case SYS_CONNECTHOST:
            return sys_connecthost(arg1, (uint32_t)arg2);

        case SYS_SENDTOADDR:
            return sys_sendtoaddr((int)arg1, arg2);

        case SYS_RECVFROMADDR:
            return sys_recvfromaddr((int)arg1, arg2);

        case SYS_CONNECTSTART:
            return sys_connectstart(arg1, (uint32_t)arg2);

        case SYS_SOCKOPTION:
            return sys_sockoption((int)arg1, (int)arg2, (uint32_t)arg3);

        case SYS_POLL:
            return sys_poll(arg1, (uint32_t)arg2, (uint32_t)arg3);

        case SYS_TLSCONNECT:
            return sys_tlsconnect(arg1, (uint32_t)arg2);

        case SYS_TLSERROR:
            return sys_tlserror(arg1, (uint32_t)arg2);

        case SYS_SPAWN:
            return sys_spawn(arg1, 0);

        case SYS_SPAWN_WITH:
            return arg2 ? sys_spawn(arg1, arg2) : -1;

        case SYS_PIPE:
            return sys_pipe(arg1);

        case SYS_THREAD_START:
            return thread_start(arg1, arg2, arg3);

        case SYS_THREAD_EXIT:
            thread_exit((int)arg1);

        case SYS_THREAD_JOIN:
            return sys_thread_join((int)arg1, arg2);

        case SYS_WAIT_WORD:
            return thread_wait_word(arg1, (uint32_t)arg2, arg3);

        case SYS_WAKE_WORD:
            return thread_wake_word(arg1, (int)arg2);

        case SYS_RENAME:
            return sys_rename(arg1, arg2);

        case SYS_DISK:
            return sys_disk(arg1, arg2);

        case SYS_PROCESSES:
            return sys_processes(arg1, (int)arg2, arg3);

        case SYS_END_PROCESS:
            return sys_end_process((int)arg1);

        case SYS_TIME:
            return sys_time(arg1);

        case SYS_BEEP:
            return sys_beep((int)arg1, (int)arg2);

        case SYS_SOUND:
            return sys_sound(arg1, (uint32_t)arg2);

        case SYS_VOLUME:
            return sys_volume((int)arg1);

        case SYS_DARK:
            return aode_dark();

        case SYS_SIGNAL:
            return signal_set_handler((int)arg1, arg2, arg3);

        case SYS_KILL:
            return sys_kill((int)arg1, (int)arg2);

        case SYS_FWRITE:
            return sys_fwrite((int)arg1, arg2, (uint32_t)arg3);

        case SYS_SEEK:
            return sys_seek((int)arg1, (int64_t)arg2, (int)arg3);

        case SYS_READDIR:
            return sys_readdir((uint32_t)arg1, arg2, (uint32_t)arg3, 0);

        case SYS_READNAMES:
            return sys_readdir((uint32_t)arg1, arg2, (uint32_t)arg3, 1);

        case SYS_MKDIR:
            return sys_mkdir(arg1);

        case SYS_UNLINK:
            return sys_unlink(arg1);

        case SYS_RMDIR:
            return sys_rmdir(arg1);

        case SYS_WRITE_FILE:
            return sys_write_file(arg1, arg2, (uint32_t)arg3);

        case SYS_SBRK:
            return sys_sbrk((int64_t)arg1);

        case SYS_MMAP:
            return sys_mmap(arg1, arg2);

        case SYS_SHARED:
            return sys_shared(arg1, arg2);

        case SYS_MUNMAP:
            return sys_munmap(arg1);

        case SYS_CHDIR:
            return sys_chdir(arg1);

        case SYS_GETCWD:
            return sys_getcwd(arg1, (uint32_t)arg2);

        case SYS_GETKEY:
            return sys_getkey();

        case SYS_GFX_INFO:
            return sys_gfx_info(arg1);

        case SYS_GFX_FILL:
            return sys_gfx_fill(arg1, arg2, (uint32_t)arg3);

        case SYS_GFX_TEXT:
            return sys_gfx_text(arg1, arg2, arg3);

        case SYS_GFX_BLIT:
            return sys_gfx_blit(arg1, arg2, arg3);

        case SYS_MOUSE:
            return sys_mouse(arg1);

        case SYS_MOUSE_EVENT:
            return sys_mouse_event(arg1);

        case SYS_TERM_SIZE:
            return terminal_cols() << 16 | terminal_rows();

        case SYS_PUT_CELL:
            return sys_put_cell((int)arg1, (int)arg2, (uint32_t)arg3);

        case SYS_WINDOW:
            return sys_window(arg1, (int)arg2, (int)arg3);

        case SYS_WINDOW_SIZE:
            return sys_window_size();

        case SYS_WINDOW_TITLE:
            return sys_window_title(arg1);

        case SYS_CLIP_SET:
            return sys_clip_set(arg1, (uint32_t)arg2);

        case SYS_CLIP_GET:
            return sys_clip_get(arg1, (uint32_t)arg2);

        case SYS_GETPID:
            return (int)process_get_current()->pid;

        case SYS_GETPPID:
            return (int)process_get_current()->parent_pid;

        default:
            return -1;
    }
}

/* int 0x80 (boot/interrupt/syscall.asm). */
void syscall_entry(cpu_context_t* ctx) {
    int common = needs_common(ctx->rax);
    if (common) common_lock();
    if (ctx->rax == SYS_SIGRETURN) {        /* replaces the whole context */
        if (signal_return(ctx) != 0) process_exit(128 + SIGKILL);
    } else {
        ctx->rax = (uint64_t)syscall_dispatch(ctx->rax, ctx->rbx, ctx->rcx, ctx->rdx);
        thread_current()->socket = 0;
    }
    if (common) common_unlock();
    asm volatile("cli");                    /* iretq turns them back on */
    int fatal = signal_deliver(ctx);
    if (fatal) process_exit(128 + fatal);
}
