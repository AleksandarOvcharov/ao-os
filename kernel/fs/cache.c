/* What was read from files lately, so that programs that read the same or different files do not wait for each other and
 * for fs_lock(). A page is found by the file's whole path, who reads (not everyone may) and its place in the file.
 *
 * shortcut: any change to any file forgets everything, because one file can have several names (FAT's short ones, links);
 * forget by the file's place on the disk when programs write a lot while others read. */
#include "fs_internal.h"
#include "pmm.h"
#include "spinlock.h"

#define PATH 100                /* longer ones are read from the disk */
#define WAYS 8                  /* where one page may be */
#define SETS_MOST 256           /* 8 MB */

typedef struct {
    uint32_t change;            /* `changes` when it was read; another number: it holds nothing */
    uint32_t user, page, size;  /* less than a whole page: the file ends there */
    char path[PATH];
} entry_t;

typedef struct {
    spinlock_t lock;
    uint32_t next;              /* the one to go */
    entry_t entry[WAYS];
} set_t;

static set_t* sets;
static uint8_t* pages;
static uint32_t nsets;
static volatile uint32_t changes = 1;

void cache_init(void) {
    if (sets) return;
    uint32_t n = SETS_MOST;                     /* at most a 32nd of the memory */
    while (n * WAYS > pmm_get_total_pages() / 32) n /= 2;
    uint64_t about = (n * sizeof(set_t) + PAGE_SIZE - 1) / PAGE_SIZE, at = n ? pmm_alloc_pages(about + n * WAYS) : 0;
    if (!at) return;
    sets = (set_t*)(uintptr_t)at;
    pages = (uint8_t*)(uintptr_t)(at + about * PAGE_SIZE);
    memset(sets, 0, n * sizeof(set_t));
    for (uint32_t i = 0; i < n; i++) sets[i].lock.rank = LOCK_FILES;
    nsets = n;
}

void cache_forget(void) {
    if (__sync_add_and_fetch(&changes, 1) == 0) __sync_add_and_fetch(&changes, 1);     /* 0: an empty entry */
}

static set_t* set_of(const char* path, uint32_t page) {
    uint32_t h = 2166136261u ^ page;
    while (*path) h = (h ^ (uint8_t)*path++) * 16777619u;
    h = (h ^ h >> 15) * 0x85EBCA6Bu;            /* or names that differ in one letter meet in the same places */
    return &sets[(h ^ h >> 13) % nsets];
}

static uint8_t* data_of(const set_t* s, int i) { return pages + ((uint64_t)(s - sets) * WAYS + (uint64_t)i) * PAGE_SIZE; }

/* With the set's lock. */
static int find(const set_t* s, const char* path, uint32_t user, uint32_t page) {
    for (int i = 0; i < WAYS; i++) {
        const entry_t* e = &s->entry[i];
        if (e->change == changes && e->page == page && e->user == user && strcmp(e->path, path) == 0) return i;
    }
    return -1;
}

static int fits(const char* path) { return nsets && path[0] == '/' && strlen(path) < PATH; }

int cache_read(const char* path, uint32_t offset, char* buffer, uint32_t len) {
    uint32_t start = changes, user = fs_user(), done = 0;
    if (!fits(path) || removable_changed()) return -1;
    do {
        uint32_t at = offset + done, in = at % PAGE_SIZE, n = 0;
        set_t* s = set_of(path, at / PAGE_SIZE);
        uint64_t flags = spin_lock(&s->lock);
        int i = find(s, path, user, at / PAGE_SIZE), last = i >= 0 && s->entry[i].size < PAGE_SIZE;
        if (i >= 0 && in < s->entry[i].size) {
            n = s->entry[i].size - in < len - done ? s->entry[i].size - in : len - done;
            memcpy(buffer + done, data_of(s, i) + in, n);
        }
        spin_unlock(&s->lock, flags);
        if (i < 0) return -1;
        done += n;
        if (last) break;
    } while (done < len);
    return changes == start ? (int)done : -1;       /* else the pieces may be from before and after a change */
}

/* Inside fs_lock(), so no file changes meanwhile. offset: where a page starts. */
void cache_keep(const char* path, uint32_t offset, const char* data, uint32_t len, int ends) {
    if (!fits(path)) return;
    for (uint32_t done = 0; done < len || (ends && done == len); done += PAGE_SIZE) {
        uint32_t page = (offset + done) / PAGE_SIZE, size = len - done < PAGE_SIZE ? len - done : PAGE_SIZE;
        if (size < PAGE_SIZE && !ends) return;
        set_t* s = set_of(path, page);
        uint64_t flags = spin_lock(&s->lock);
        int i = find(s, path, fs_user(), page);
        for (int k = 0; k < WAYS && i < 0; k++) if (s->entry[k].change != changes) i = k;
        if (i < 0) i = (int)(s->next++ % WAYS);
        entry_t* e = &s->entry[i];
        e->change = changes;
        e->user = fs_user();
        e->page = page;
        e->size = size;
        strcpy(e->path, path);
        memcpy(data_of(s, i), data + done, size);
        spin_unlock(&s->lock, flags);
    }
}
