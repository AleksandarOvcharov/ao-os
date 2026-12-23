/* Starting a program from the desktop: in a window of its own, or in the terminal */
#include "../wm/wm.h"
#include "aob.h"
#include "fs.h"
#include "process.h"
#include "string.h"

int aode_launch(const char* cmdline) {
    char name[FS_MAX_FILENAME];
    size_t n = 0;
    while (cmdline[n] && cmdline[n] != ' ' && n < sizeof name - 1) { name[n] = cmdline[n]; n++; }
    name[n] = '\0';
    aob_header_t h;
    if (fs_read_at(name, 0, (char*)&h, sizeof h) != (int)sizeof h || h.magic != AOB_MAGIC) return -1;
    if (!(h.flags & AOB_FLAG_WINDOW)) return termwin_run(cmdline);
    int pid = aob_start(name, cmdline, -1, -1);
    if (pid < 0) return -1;
    process_detach((uint64_t)pid);
    return 0;
}
