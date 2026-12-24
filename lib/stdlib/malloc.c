/* The heap: blocks in the order of their addresses, each after a header; free ones next to each other become one.
 * shortcut: the first free block that fits is found from the start, so many thousand blocks are slow; keep
 * lists by size when a program needs that. */
#include "ao/console.h"
#include "ao/memory.h"
#include "ao/process.h"
#include "ao/thread.h"
#include "stdlib.h"
#include "string.h"

typedef struct block {
    struct block* next;
    size_t size;                    /* without the header; the lowest bit: in use */
} block_t;                          /* 16 bytes, as every block must begin at a multiple of 16 */

#define ROOM(b) ((b)->size & ~(size_t)1)
#define MORE 0x10000                /* asked of the kernel at once */

static ao_mutex_t lock;
static block_t *first, *last;

static int joins(const block_t* b) { return b->next && (char*)(b + 1) + ROOM(b) == (char*)b->next && !(b->next->size & 1); }

static void join(block_t* b) {
    if (last == b->next) last = b;
    b->size += sizeof *b + b->next->size;
    b->next = b->next->next;
}

/* A new block at the end. ao_sbrk() may also be used by the program itself: then there is a gap before it. */
static block_t* grow(size_t size) {
    size_t bytes = (size + sizeof(block_t) + 16 + MORE - 1) / MORE * MORE;
    char* at = ao_sbrk((long)bytes);
    if (at == (char*)-1) return 0;
    size_t skip = -(uintptr_t)at & 15;
    block_t* b = (block_t*)(at + skip);
    b->next = 0;
    b->size = (bytes - skip - sizeof *b) & ~(size_t)15;
    if (last) last->next = b; else first = b;
    block_t* before = last;
    last = b;
    if (before && !(before->size & 1) && joins(before)) { join(before); return before; }
    return b;
}

void* malloc(size_t size) {
    if (size > (size_t)1 << 40) return 0;
    size = size ? (size + 15) & ~(size_t)15 : 16;
    ao_lock(&lock);
    block_t* b = first;
    while (b && (b->size & 1 || b->size < size)) b = b->next;
    if (!b) b = grow(size);
    if (b && b->size >= size + 2 * sizeof *b) {         /* the rest stays free */
        block_t* rest = (block_t*)((char*)(b + 1) + size);
        rest->next = b->next;
        rest->size = b->size - size - sizeof *b;
        if (last == b) last = rest;
        b->next = rest;
        b->size = size;
    }
    if (b) b->size |= 1;
    ao_unlock(&lock);
    return b ? b + 1 : 0;
}

void free(void* p) {
    if (!p) return;
    ao_lock(&lock);
    block_t *b = first, *before = 0;
    while (b && b + 1 != p) { before = b; b = b->next; }
    if (!b || !(b->size & 1)) {
        ao_println("free: not a block in use");
        ao_exit(134);
    }
    b->size &= ~(size_t)1;
    if (joins(b)) join(b);
    if (before && !(before->size & 1) && joins(before)) join(before);
    ao_unlock(&lock);
}

void* calloc(size_t count, size_t size) {
    size_t bytes;
    void* p = __builtin_mul_overflow(count, size, &bytes) ? 0 : malloc(bytes);
    return p ? memset(p, 0, bytes) : 0;
}

void* realloc(void* old, size_t size) {
    if (!old) return malloc(size);
    size_t had = ROOM((block_t*)old - 1);
    if (size <= had) return old;
    void* p = malloc(size);
    if (!p) return 0;
    memcpy(p, old, had);
    free(old);
    return p;
}

int atoi(const char* s) {
    unsigned n = 0;
    while (*s == ' ') s++;
    int minus = *s == '-';
    if (*s == '-' || *s == '+') s++;
    while (*s >= '0' && *s <= '9') n = n * 10 + (unsigned)(*s++ - '0');
    return (int)(minus ? -n : n);
}
