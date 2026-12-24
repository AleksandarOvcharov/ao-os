/* The clipboard: what was copied last, for every program */
#include "clipboard.h"
#include "entropy.h"
#include "string.h"

static char clip[CLIPBOARD_MAX];
static uint32_t clip_len;

int clipboard_set(const char* text, uint32_t len) {
    if (len > CLIPBOARD_MAX) return -1;
    uint64_t flags = arch_irq_save();
    memcpy(clip, text, len);
    clip_len = len;
    arch_irq_restore(flags);
    return 0;
}

int clipboard_get(char* out, uint32_t max) {
    uint64_t flags = arch_irq_save();
    uint32_t n = clip_len < max ? clip_len : max;
    memcpy(out, clip, n);
    arch_irq_restore(flags);
    return (int)n;
}
