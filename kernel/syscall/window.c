/* SYS_WINDOW and SYS_WINDOW_SIZE: a program's window on the desktop */
#include "syscall_internal.h"
#include "aode.h"

int sys_window(uint64_t title, int w, int h) {
    long len = user_str_len(title);
    if (len < 0 || !aode_active()) return -1;
    char s[32];
    if (len > 31) len = 31;
    for (long i = 0; i < len; i++) s[i] = ((const char*)(uintptr_t)title)[i];
    s[len] = '\0';
    return aode_window(s, w, h);
}

int sys_window_size(void) {
    int w, h;
    return aode_active() && aode_window_size(&w, &h) == 0 ? w << 16 | h : -1;
}
