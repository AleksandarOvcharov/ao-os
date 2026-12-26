#include "shared.h"
#include "spinlock.h"
#include "pmm.h"
#include "process.h"
#include "string.h"

#define SHARED 16
#define SHARED_PAGES 1024       /* 4 MiB. shortcut: in one piece and taken at once; page by page when programs need more */

static struct {
    char name[32];
    uint32_t user;              /* programs of others do not see it */
    int users;
    uint64_t at, pages;
} shared[SHARED];
static spinlock_t lock = SPINLOCK(LOCK_SHARED);        /* who uses it keeps what it says about it: users > 0 */

/* With the lock. */
static int find(const char* name, uint32_t user) {
    for (int n = 0; n < SHARED; n++) if (shared[n].users && shared[n].user == user && strcmp(shared[n].name, name) == 0) return n;
    return -1;
}

int shared_open(const char* name, uint64_t size) {
    uint64_t pages = size / PAGE_SIZE + (size % PAGE_SIZE != 0);
    if (!name[0] || strlen(name) >= sizeof shared[0].name || !pages || pages > SHARED_PAGES) return -1;
    uint32_t user = process_get_current()->user;
    uint64_t at = 0;
    for (;;) {
        uint64_t flags = spin_lock(&lock);
        int n = find(name, user), old = n >= 0;
        if (old && pages > shared[n].pages) n = -1;
        if (!old && at) {
            for (n = 0; n < SHARED && shared[n].users; ) n++;
            if (n == SHARED) n = -1;
        }
        if (n >= 0 && !old) {
            strcpy(shared[n].name, name);
            shared[n].user = user;
            shared[n].at = at;
            shared[n].pages = pages;
        }
        if (n >= 0) shared[n].users++;
        spin_unlock(&lock, flags);
        if (old || at) {
            if (at && (old || n < 0)) pmm_free_pages(at, pages);
            return n;
        }
        at = pages + PROCESS_SPARE_PAGES <= pmm_get_free_pages() ? pmm_alloc_pages(pages) : 0;     /* then look again: another may have made it */
        if (!at) return -1;
        memset((void*)(uintptr_t)at, 0, pages * PAGE_SIZE);
    }
}

uint64_t shared_page(int at, uint64_t offset) { return shared[at].at + offset; }

void shared_drop(int at) {
    uint64_t flags = spin_lock(&lock), from = shared[at].at, pages = shared[at].pages;
    int last = --shared[at].users == 0;
    spin_unlock(&lock, flags);
    if (last) pmm_free_pages(from, pages);
}
