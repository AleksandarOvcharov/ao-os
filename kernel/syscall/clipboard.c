/* SYS_CLIP_SET and SYS_CLIP_GET: the text that was copied last */
#include "syscall_internal.h"
#include "clipboard.h"

int sys_clip_set(uint64_t text, uint32_t len) {
    char* copy = len <= CLIPBOARD_MAX ? user_whole(text, len) : 0;
    if (!copy) return -1;
    int r = clipboard_set(copy, len);
    user_whole_free(copy, len);
    return r;
}

/* Returns the whole size, also when max is less. */
int sys_clip_get(uint64_t out, uint32_t max) {
    if (max > CLIPBOARD_MAX) max = CLIPBOARD_MAX;
    if (!user_out_ok(out, max)) return -1;
    user_access_begin();                /* all of one text: it cannot be changed in between */
    clipboard_get(0, (char*)(uintptr_t)out, max);
    user_access_end();
    return (int)clipboard_size();
}
