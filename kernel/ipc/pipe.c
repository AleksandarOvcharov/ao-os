#include "pipe.h"
#include "ksignal.h"
#include "pmm.h"
#include "process.h"
#include "spinlock.h"
#include "string.h"

/* Fixed-size ring-buffer pipes. Handles (kernel/handle/) stand for their ends. Whoever finds one full or empty sleeps until the other side has
 * done something. */

typedef struct {
    spinlock_t lock;                /* for the rest */
    uint8_t* buf;                   /* PIPE_BUF_SIZE, while it is used */
    uint32_t head, tail, count;
    int readers, writers;           /* handles; free when both are 0 */
} pipe_t;

static pipe_t pipes[MAX_PIPES] = { [0 ... MAX_PIPES - 1] = { .lock = SPINLOCK(LOCK_PIPE) } };

int pipe_create(void) {
    for (int i = 0; i < MAX_PIPES; i++) {
        pipe_t* p = &pipes[i];
        uint64_t flags = spin_lock(&p->lock), page = 0;
        int free = !p->readers && !p->writers;
        if (free) page = pmm_get_free_pages() > PROCESS_SPARE_PAGES ? pmm_alloc_page() : 0;
        if (page) {
            p->buf = (uint8_t*)(uintptr_t)page;
            p->head = p->tail = p->count = 0;
            p->readers = p->writers = 1;
        }
        spin_unlock(&p->lock, flags);
        if (free) return page ? i : -1;
    }
    return -1;
}

int pipe_write(int idx, const void* data, uint32_t len) {
    if (idx < 0 || idx >= MAX_PIPES) return -1;
    pipe_t* p = &pipes[idx];
    const uint8_t* src = (const uint8_t*)data;
    uint32_t written = 0;

    while (written < len) {
        uint64_t flags = spin_lock(&p->lock);
        if (!p->readers) {
            spin_unlock(&p->lock, flags);
            return written > 0 ? (int)written : -1;
        }
        uint32_t n = PIPE_BUF_SIZE - p->count;
        if (n > len - written) n = len - written;
        if (n > PIPE_BUF_SIZE - p->head) n = PIPE_BUF_SIZE - p->head;       /* the rest in the next round */
        memcpy(p->buf + p->head, src + written, n);
        p->head = (p->head + n) % PIPE_BUF_SIZE;
        p->count += n;
        written += n;
        process_wake_all(p);
        if (!n) process_wait_on(p, &p->lock);
        spin_unlock(&p->lock, flags);
        if (!n && signal_ending()) return -1;       /* the caller still has to give its handle back */
    }
    return (int)written;
}

int pipe_read(int idx, void* data, uint32_t maxlen) {
    if (idx < 0 || idx >= MAX_PIPES || maxlen == 0) return 0;
    pipe_t* p = &pipes[idx];
    uint8_t* dst = (uint8_t*)data;

    uint64_t flags = spin_lock(&p->lock);
    while (p->count == 0) {
        if (!p->writers) {          /* empty and no more writers: EOF */
            spin_unlock(&p->lock, flags);
            return 0;
        }
        process_wait_on(p, &p->lock);
        spin_unlock(&p->lock, flags);
        if (signal_ending()) return -1;
        flags = spin_lock(&p->lock);
    }

    uint32_t n = 0;
    while (n < maxlen && p->count > 0) {
        uint32_t piece = p->count < maxlen - n ? p->count : maxlen - n;
        if (piece > PIPE_BUF_SIZE - p->tail) piece = PIPE_BUF_SIZE - p->tail;
        memcpy(dst + n, p->buf + p->tail, piece);
        p->tail = (p->tail + piece) % PIPE_BUF_SIZE;
        p->count -= piece;
        n += piece;
    }
    process_wake_all(p);
    spin_unlock(&p->lock, flags);
    return (int)n;
}

static void count(int idx, int readers, int writers) {
    uint64_t flags = spin_lock(&pipes[idx].lock);
    pipes[idx].readers += readers;
    pipes[idx].writers += writers;
    process_wake_all(&pipes[idx]);
    if (!pipes[idx].readers && !pipes[idx].writers) pmm_free_page((uint64_t)(uintptr_t)pipes[idx].buf);
    spin_unlock(&pipes[idx].lock, flags);
}

void pipe_share_read_end(int idx) { count(idx, 1, 0); }
void pipe_share_write_end(int idx) { count(idx, 0, 1); }
void pipe_close_read_end(int idx) { count(idx, -1, 0); }
void pipe_close_write_end(int idx) { count(idx, 0, -1); }
