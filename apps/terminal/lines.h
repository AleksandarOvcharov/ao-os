/* Lines of text from a file (argv[i]) or, with none, from standard input (the keyboard or a pipe). */
#ifndef APPS_LINES_H
#define APPS_LINES_H

#include "ao.h"
#include "cp1251.h"

static int src_fd = -1;
static char src_buf[512];
static int src_len, src_pos;

static void lines_open(const char* file) {
    if (!file) return;
    src_fd = ao_open(file);
    if (src_fd < 0) {
        ao_print("cannot open ");
        ao_println(file);
        ao_exit(1);
    }
}

/* Next line without its newline, cut after max-1 bytes or before. One in a file from before UTF-8 becomes UTF-8. 0 at the end. */
static int next_line(char* out, int max) {
    if (src_fd < 0) return ao_readline(out, max) >= 0;

    int n = 0, cut = 0, old, size;
    for (;;) {
        if (src_pos == src_len) {
            src_len = ao_read(src_fd, src_buf, sizeof src_buf);
            src_pos = 0;
            if (src_len <= 0) { src_len = 0; if (n == 0) return 0; break; }
        }
        char c = src_buf[src_pos++];
        if (c == '\n') break;
        if (c == '\r') continue;
        if (n < max - 1) out[n++] = c;
        else cut = 1;
    }
    if (cut) n -= utf8_unfinished(out, n);
    if ((size = text_from_file(out, n, max - 1, &old)) >= 0) n = size;
    out[n] = '\0';
    return 1;
}

#endif
