/* SYS_WINDOW, SYS_WINDOW_TITLE and SYS_WINDOW_SIZE: a program's window on the desktop */
#include "syscall_internal.h"
#include "aode.h"

/* Copies a title from the program, cut to what a window keeps. 0, or -1. */
static int copy_title(uint64_t title, char out[32]) {
    long len = user_str_len(title);
    if (len < 0 || !aode_active()) return -1;
    if (len > 31) len = 31;
    for (long i = 0; i < len; i++) out[i] = ((const char*)(uintptr_t)title)[i];
    out[len] = '\0';
    return 0;
}

int sys_window(uint64_t title, int w, int h) {
    char s[32];
    return copy_title(title, s) == 0 ? aode_window(s, w, h) : -1;
}

int sys_window_title(uint64_t title) {
    char s[32];
    return copy_title(title, s) == 0 ? aode_window_title(s) : -1;
}

int sys_window_size(void) {
    int w, h;
    return aode_active() && aode_window_size(&w, &h) == 0 ? w << 16 | h : -1;
}
