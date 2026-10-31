#include "pipe.h"

/* Fixed-size ring-buffer pipes, independent of the file-descriptor table in
 * syscall.c. Blocking uses the same tight-busy-wait style already used by
 * SYS_GETCHAR/process.c's spin loops - this kernel is fully preemptible, so
 * the timer tick lets the other side of the pipe actually run. */

typedef struct {
    uint8_t buf[PIPE_BUF_SIZE];
    uint32_t head, tail, count;
    int read_open, write_open;
    int used;
} pipe_t;

static pipe_t pipes[MAX_PIPES];

int pipe_create(void) {
    for (int i = 0; i < MAX_PIPES; i++) {
        if (!pipes[i].used) {
            pipes[i].head = 0;
            pipes[i].tail = 0;
            pipes[i].count = 0;
            pipes[i].read_open = 1;
            pipes[i].write_open = 1;
            pipes[i].used = 1;
            return i;
        }
    }
    return -1;
}

int pipe_write(int idx, const void* data, uint32_t len) {
    if (idx < 0 || idx >= MAX_PIPES || !pipes[idx].used) return -1;
    const uint8_t* src = (const uint8_t*)data;
    uint32_t written = 0;

    while (written < len) {
        if (!pipes[idx].read_open) return written > 0 ? (int)written : -1;
        if (pipes[idx].count >= PIPE_BUF_SIZE) continue;  /* full, busy-wait */

        pipes[idx].buf[pipes[idx].head] = src[written];
        pipes[idx].head = (pipes[idx].head + 1) % PIPE_BUF_SIZE;
        pipes[idx].count++;
        written++;
    }
    return (int)written;
}

int pipe_read(int idx, void* data, uint32_t maxlen) {
    if (idx < 0 || idx >= MAX_PIPES || !pipes[idx].used || maxlen == 0) return 0;
    uint8_t* dst = (uint8_t*)data;

    while (pipes[idx].count == 0) {
        if (!pipes[idx].write_open) return 0;  /* empty and no more writers: EOF */
    }

    uint32_t n = 0;
    while (n < maxlen && pipes[idx].count > 0) {
        dst[n] = pipes[idx].buf[pipes[idx].tail];
        pipes[idx].tail = (pipes[idx].tail + 1) % PIPE_BUF_SIZE;
        pipes[idx].count--;
        n++;
    }
    return (int)n;
}

void pipe_close_read_end(int idx) {
    if (idx < 0 || idx >= MAX_PIPES || !pipes[idx].used) return;
    pipes[idx].read_open = 0;
    if (!pipes[idx].read_open && !pipes[idx].write_open) pipes[idx].used = 0;
}

void pipe_close_write_end(int idx) {
    if (idx < 0 || idx >= MAX_PIPES || !pipes[idx].used) return;
    pipes[idx].write_open = 0;
    if (!pipes[idx].read_open && !pipes[idx].write_open) pipes[idx].used = 0;
}
