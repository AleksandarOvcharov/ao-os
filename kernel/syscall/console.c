/* Standard input and output of a process (terminal or pipe), and SYS_SYSINFO. */
#include "syscall_internal.h"
#include "vga.h"
#include "keyboard.h"
#include "cp1251.h"
#include "aode.h"
#include "pipe.h"
#include "ksignal.h"
#include "version.h"

/* Writes len bytes to this process's stdout - the real terminal, or a pipe
 * if redirected via process_t.stdout_pipe (see aob_start()).
 * Returns the byte count written (always len, unless a redirected pipe's
 * reader has gone away, in which case it stops early - see pipe_write()). */
int write_stdout(process_t* self, const char* data, uint32_t len) {
    if (self && self->stdout_pipe >= 0) return pipe_write(self->stdout_pipe, data, len);
    for (uint32_t i = 0; i < len; i++) terminal_putchar(data[i]);
    return (int)len;
}

/* Blocks until one byte of input is available on this process's stdin -
 * the real keyboard (only once this process is the foreground owner - see
 * process_is_foreground()), or a pipe if redirected via
 * process_t.stdin_pipe. Returns the byte, or -1 on pipe EOF (never
 * returned on the keyboard path, which always blocks until a real key
 * arrives). */
int read_stdin_byte(process_t* self) {
    if (self && self->stdin_pipe >= 0) {
        uint8_t c;
        int n = pipe_read(self->stdin_pipe, &c, 1);
        return n > 0 ? (int)c : -1;
    }
    uint64_t pid = self ? self->pid : 0;
    unsigned char c = 0;
    while (c == 0) {
        if (aode_has_window()) c = (unsigned char)aode_getkey();
        else if (process_is_foreground(pid)) c = keyboard_getchar();
        signal_interrupted();           /* a fatal signal ends the wait */
        if (!c) process_idle();
    }
    return (int)c;
}

int sys_readline(uint64_t addr, uint32_t maxlen) {
    char* buf = (char*)(uintptr_t)addr;
        if (!buf || maxlen == 0) return -1;
    if (!user_out_ok(addr, maxlen)) return -1;
    process_t* self = process_get_current();
    int piped = self && self->stdin_pipe >= 0;
    uint32_t i = 0;
    while (i < maxlen - 1) {
        int c = read_stdin_byte(self);
        if (c < 0) {
            /* Pipe EOF. Nothing at all gathered yet - tell the
             * caller the stream is over rather than returning an
             * empty line indistinguishable from a blank one. */
            if (i == 0) return -1;
            break;
        } else if (c == '\n' || c == '\r') {
            if (!piped) terminal_putchar('\n');
            break;
        } else if (c == '\b') {
            if (i > 0) {
                i--;
                if (!piped) terminal_backspace();
            }
        } else if (cp1251_is_text(c)) {
            buf[i++] = (char)c;
            if (!piped) terminal_putchar((char)c);
        }
    }
    buf[i] = '\0';
    return (int)i;
}

int sys_sysinfo(uint64_t addr, uint32_t maxlen) {
    char* buf = (char*)(uintptr_t)addr;
        if (!buf || maxlen < 2) return -1;  /* maxlen-2 below would underflow otherwise */
    if (!user_out_ok(addr, maxlen)) return -1;
    const char* name = "AO-OS";
    const char* ver  = KERNEL_VERSION_STRING;
    uint32_t i = 0;
    while (*name && i < maxlen - 2) buf[i++] = *name++;
    buf[i++] = ' ';
    while (*ver  && i < maxlen - 1) buf[i++] = *ver++;
    buf[i] = '\0';
    return (int)i;
}
