/* SYS_READLINE and SYS_SYSINFO. */
#include "syscall_internal.h"
#include "vga.h"
#include "utf8.h"
#include "version.h"

int sys_readline(uint64_t addr, uint32_t maxlen) {
    if (!addr || maxlen == 0 || !user_out_ok(addr, maxlen)) return -1;
    char* buf = user_piece(&maxlen);
    if (!buf) return -1;
    process_t* self = process_get_current();
    if (self->handles[0].kind == HANDLE_TERMINAL) {
        int n = handle_read(self, 0, buf, maxlen - 1);
        if (n > 0 && buf[n - 1] == '\n') n--;
        if (n < 0) n = 0;
        buf[n] = '\0';
        return copy_to_user(addr, buf, (uint64_t)n + 1) == 0 ? n : -1;
    }
    uint32_t i = 0;
    while (i < maxlen - 1) {
        int c = handle_read_byte(self);
        if (c < 0) {
            /* Pipe EOF. Nothing at all gathered yet - tell the
             * caller the stream is over rather than returning an
             * empty line indistinguishable from a blank one. */
            if (i == 0) return -1;
            break;
        } else if (c == '\n' || c == '\r') {
            break;
        } else if (c == '\b') {
            if (i > 0) i -= (uint32_t)utf8_before(buf, (int)i);
        } else if (c >= ' ' && c != 0x7F) {
            buf[i++] = (char)c;
        }
    }
    buf[i] = '\0';
    return copy_to_user(addr, buf, i + 1) == 0 ? (int)i : -1;
}

int sys_sysinfo(uint64_t addr, uint32_t maxlen) {
    if (!addr || maxlen < 2 || !user_out_ok(addr, maxlen)) return -1;     /* maxlen-2 below would underflow otherwise */
    char* buf = user_piece(&maxlen);
    if (!buf) return -1;
    const char* name = "AO-OS";
    const char* ver  = KERNEL_VERSION_STRING;
    uint32_t i = 0;
    while (*name && i < maxlen - 2) buf[i++] = *name++;
    buf[i++] = ' ';
    while (*ver  && i < maxlen - 1) buf[i++] = *ver++;
    buf[i] = '\0';
    return copy_to_user(addr, buf, i + 1) == 0 ? (int)i : -1;
}
