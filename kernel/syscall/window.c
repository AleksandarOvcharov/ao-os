/* SYS_WINDOW, SYS_WINDOW_TITLE and SYS_WINDOW_SIZE: a program's window on the desktop */
#include "syscall_internal.h"
#include "aode.h"
#include "ao/desktop.h"
#include "utf8.h"

/* Copies a title from the program, cut to what a window keeps. 0, or -1. */
static int copy_title(uint64_t title, char out[WINDOW_TITLE]) {
    long len = user_str_len(title);
    if (len < 0 || !aode_draws()) return -1;
    if (len > WINDOW_TITLE) len = WINDOW_TITLE;
    if (copy_from_user(out, title, (uint64_t)len) != 0) return -1;
    if (len == WINDOW_TITLE) len = utf8_cut(out, WINDOW_TITLE - 1);
    out[len] = '\0';
    return 0;
}

int sys_window(uint64_t title, int w, int h) {
    char s[WINDOW_TITLE];
    return copy_title(title, s) == 0 ? aode_window(s, w, h) : -1;
}

int sys_window_title(uint64_t title) {
    char s[WINDOW_TITLE];
    return copy_title(title, s) == 0 ? aode_window_title(s) : -1;
}

int sys_window_size(void) {
    int w, h;
    return aode_active() && aode_window_size(&w, &h) == 0 ? w << 16 | h : -1;
}
