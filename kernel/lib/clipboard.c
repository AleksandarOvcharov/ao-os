/* The clipboard: one piece of text, in pages of its own */
#include "clipboard.h"
#include "entropy.h"
#include "pmm.h"
#include "string.h"

static char* text;
static uint32_t size;

static uint64_t pages(uint32_t len) { return (len + PAGE_SIZE - 1) / PAGE_SIZE; }

int clipboard_set(const char* from, uint32_t len) {
    if (len > CLIPBOARD_MAX) return -1;
    for (uint32_t i = 0; i < len; i++) if (!from[i]) return -1;
    char* now = len ? (char*)(uintptr_t)pmm_alloc_pages(pages(len)) : 0;
    if (len && !now) return -1;
    memcpy(now, from, len);

    uint64_t flags = arch_irq_save();           /* another process may be reading it */
    char* old = text;
    uint32_t old_size = size;
    text = now;
    size = len;
    arch_irq_restore(flags);
    if (old) pmm_free_pages((uint64_t)(uintptr_t)old, pages(old_size));
    return 0;
}

uint32_t clipboard_get(uint32_t at, char* out, uint32_t max) {
    uint64_t flags = arch_irq_save();
    uint32_t n = at < size ? size - at : 0;
    if (n > max) n = max;
    if (n) memcpy(out, text + at, n);
    arch_irq_restore(flags);
    return n;
}

uint32_t clipboard_size(void) { return size; }
