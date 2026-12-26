/* Starting a program from the desktop: in a window of its own, or in the terminal */
#include "../wm/wm.h"
#include "aob.h"
#include "fs.h"
#include "process.h"
#include "string.h"
#include "utf8.h"

/* "Not found: paint" for "/bin/paint.aob" */
static void not_found(const char* path) {
    char text[64] = "Not found: ";
    for (const char* p = path; *p; p++) if (*p == '/') path = p + 1;
    size_t len = strlen(path), n = strlen(text);
    if (len > 4 && strcmp(path + len - 4, ".aob") == 0) len -= 4;
    if (len > sizeof text - 1 - n) len = (size_t)utf8_cut(path, (int)(sizeof text - 1 - n));
    memcpy(text + n, path, len);
    text[n + len] = '\0';
    taskbar_say(text);
}

void aode_launch(const char* cmdline) {
    char name[FS_MAX_FILENAME];
    const char *rest = cmdline, *word;
    int n = next_word(&rest, &word);
    if (n <= 0 || n >= (int)sizeof name) return;
    memcpy(name, word, (size_t)n);
    name[n] = '\0';
    aob_header_t h;
    if (fs_read_at(name, 0, (char*)&h, sizeof h) != (int)sizeof h || h.magic != AOB_MAGIC) { not_found(name); return; }
    if (!(h.flags & AOB_FLAG_WINDOW)) {
        if (termwin_run(cmdline) != 0) taskbar_say("No room for another terminal");
        return;
    }
    int pid = aob_start(name, cmdline, 0);
    if (pid < 0) taskbar_say("No room for another program");
    else process_detach((uint64_t)pid);
}
