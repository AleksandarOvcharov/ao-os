#include "shared.h"
#include "entropy.h"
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

int shared_open(const char* name, uint64_t size) {
    uint64_t pages = size / PAGE_SIZE + (size % PAGE_SIZE != 0);
    if (!name[0] || strlen(name) >= sizeof shared[0].name || !pages || pages > SHARED_PAGES) return -1;
    uint32_t user = process_get_current()->user;
    uint64_t flags = arch_irq_save();
    int n = 0, result = -1;
    while (n < SHARED && !(shared[n].users && shared[n].user == user && strcmp(shared[n].name, name) == 0)) n++;
    if (n < SHARED) {
        if (pages <= shared[n].pages) result = n;
    } else {
        for (n = 0; n < SHARED && shared[n].users; ) n++;
        uint64_t at = n < SHARED && pages + PROCESS_SPARE_PAGES <= pmm_get_free_pages() ? pmm_alloc_pages(pages) : 0;
        if (at) {
            memset((void*)(uintptr_t)at, 0, pages * PAGE_SIZE);
            strcpy(shared[n].name, name);
            shared[n].user = user;
            shared[n].at = at;
            shared[n].pages = pages;
            result = n;
        }
    }
    if (result >= 0) shared[result].users++;
    arch_irq_restore(flags);
    return result;
}

uint64_t shared_page(int at, uint64_t offset) { return shared[at].at + offset; }

void shared_drop(int at) {
    uint64_t flags = arch_irq_save();
    if (--shared[at].users == 0) pmm_free_pages(shared[at].at, shared[at].pages);
    arch_irq_restore(flags);
}
