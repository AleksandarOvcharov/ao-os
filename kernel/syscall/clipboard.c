/* SYS_CLIP_SET and SYS_CLIP_GET: the text that was copied last */
#include "syscall_internal.h"
#include "clipboard.h"

int sys_clip_set(uint64_t text, uint32_t len) {
    if (len > CLIPBOARD_MAX || !user_buf_ok(text, len)) return -1;
    return clipboard_set((const char*)(uintptr_t)text, len);
}

/* Returns the whole size, also when max is less. */
int sys_clip_get(uint64_t out, uint32_t max) {
    if (max > CLIPBOARD_MAX) max = CLIPBOARD_MAX;
    if (!user_out_ok(out, max)) return -1;
    clipboard_get(0, (char*)(uintptr_t)out, max);
    return (int)clipboard_size();
}
