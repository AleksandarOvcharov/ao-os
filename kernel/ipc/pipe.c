#include "pipe.h"
#include "ksignal.h"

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

/* The two ends run in different processes and are preempted at any point, so
 * every look at the ring buffer and every update of it happens with
 * interrupts off. That also makes the compiler reload the fields on each pass
 * of a wait loop - without it, waiting on a full pipe compiled into a jump to
 * itself. */
static inline uint64_t pipe_lock(void) {
    uint64_t flags;
    asm volatile("pushfq; popq %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void pipe_unlock(uint64_t flags) {
    asm volatile("pushq %0; popfq" : : "r"(flags) : "memory", "cc");
}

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
        uint64_t flags = pipe_lock();
        if (!pipes[idx].read_open) {
            pipe_unlock(flags);
            return written > 0 ? (int)written : -1;
        }
        int full = pipes[idx].count >= PIPE_BUF_SIZE;
        if (!full) {
            pipes[idx].buf[pipes[idx].head] = src[written];
            pipes[idx].head = (pipes[idx].head + 1) % PIPE_BUF_SIZE;
            pipes[idx].count++;
            written++;
        }
        pipe_unlock(flags);
        signal_interrupted();
        if (full) asm volatile("hlt");      /* wait for the reader; a tick wakes us */
    }
    return (int)written;
}

int pipe_read(int idx, void* data, uint32_t maxlen) {
    if (idx < 0 || idx >= MAX_PIPES || !pipes[idx].used || maxlen == 0) return 0;
    uint8_t* dst = (uint8_t*)data;

    uint64_t flags = pipe_lock();
    while (pipes[idx].count == 0) {
        if (!pipes[idx].write_open) {  /* empty and no more writers: EOF */
            pipe_unlock(flags);
            return 0;
        }
        pipe_unlock(flags);
        signal_interrupted();
        asm volatile("hlt");                /* wait for the writer; a tick wakes us */
        flags = pipe_lock();
    }

    uint32_t n = 0;
    while (n < maxlen && pipes[idx].count > 0) {
        dst[n] = pipes[idx].buf[pipes[idx].tail];
        pipes[idx].tail = (pipes[idx].tail + 1) % PIPE_BUF_SIZE;
        pipes[idx].count--;
        n++;
    }
    pipe_unlock(flags);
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
