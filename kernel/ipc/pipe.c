#include "pipe.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"
#include "entropy.h"

/* Fixed-size ring-buffer pipes. Handles (kernel/handle/) stand for their ends. Whoever finds one full or empty sleeps until the other side has
 * done something. */

typedef struct {
    uint8_t* buf;                   /* PIPE_BUF_SIZE, while it is used */
    uint32_t head, tail, count;
    int readers, writers;           /* handles; free when both are 0 */
} pipe_t;

static pipe_t pipes[MAX_PIPES];

/* The two ends run in different processes and are preempted at any point, so
 * every look at the ring buffer and every update of it happens with
 * interrupts off. */
int pipe_create(void) {
    uint64_t flags = arch_irq_save();
    for (int i = 0; i < MAX_PIPES; i++) {
        if (!pipes[i].readers && !pipes[i].writers) {
            uint64_t page = pmm_get_free_pages() > PROCESS_SPARE_PAGES ? pmm_alloc_page() : 0;
            if (!page) break;
            pipes[i].buf = (uint8_t*)(uintptr_t)page;
            pipes[i].head = 0;
            pipes[i].tail = 0;
            pipes[i].count = 0;
            pipes[i].readers = 1;
            pipes[i].writers = 1;
            arch_irq_restore(flags);
            return i;
        }
    }
    arch_irq_restore(flags);
    return -1;
}

int pipe_write(int idx, const void* data, uint32_t len) {
    if (idx < 0 || idx >= MAX_PIPES) return -1;
    const uint8_t* src = (const uint8_t*)data;
    uint32_t written = 0;

    while (written < len) {
        uint64_t flags = arch_irq_save();
        if (!pipes[idx].readers) {
            arch_irq_restore(flags);
            return written > 0 ? (int)written : -1;
        }
        int full = pipes[idx].count >= PIPE_BUF_SIZE;
        if (!full) {
            pipes[idx].buf[pipes[idx].head] = src[written];
            pipes[idx].head = (pipes[idx].head + 1) % PIPE_BUF_SIZE;
            pipes[idx].count++;
            written++;
        }
        if (full) {
            process_wake_all(&pipes[idx]);
            process_wait_on(&pipes[idx], 0);
        }
        arch_irq_restore(flags);
        if (full && signal_ending()) return -1;     /* the caller still has to give its handle back */
    }
    process_wake_all(&pipes[idx]);
    return (int)written;
}

int pipe_read(int idx, void* data, uint32_t maxlen) {
    if (idx < 0 || idx >= MAX_PIPES || maxlen == 0) return 0;
    uint8_t* dst = (uint8_t*)data;

    uint64_t flags = arch_irq_save();
    while (pipes[idx].count == 0) {
        if (!pipes[idx].writers) {  /* empty and no more writers: EOF */
            arch_irq_restore(flags);
            return 0;
        }
        process_wait_on(&pipes[idx], 0);
        arch_irq_restore(flags);
        if (signal_ending()) return -1;
        flags = arch_irq_save();
    }

    uint32_t n = 0;
    while (n < maxlen && pipes[idx].count > 0) {
        dst[n] = pipes[idx].buf[pipes[idx].tail];
        pipes[idx].tail = (pipes[idx].tail + 1) % PIPE_BUF_SIZE;
        pipes[idx].count--;
        n++;
    }
    process_wake_all(&pipes[idx]);
    arch_irq_restore(flags);
    return (int)n;
}

static void count(int idx, int readers, int writers) {
    uint64_t flags = arch_irq_save();
    pipes[idx].readers += readers;
    pipes[idx].writers += writers;
    process_wake_all(&pipes[idx]);
    if (!pipes[idx].readers && !pipes[idx].writers) pmm_free_page((uint64_t)(uintptr_t)pipes[idx].buf);
    arch_irq_restore(flags);
}

void pipe_share_read_end(int idx) { count(idx, 1, 0); }
void pipe_share_write_end(int idx) { count(idx, 0, 1); }
void pipe_close_read_end(int idx) { count(idx, -1, 0); }
void pipe_close_write_end(int idx) { count(idx, 0, -1); }
