/* install: starts the installer, in a window or with the whole screen; "install text" asks in the terminal. */
#include "commands_internal.h"
#include "gfx.h"
#include "installer.h"
#include "../core/shell_internal.h"

void cmd_install(const char* args) {
    if (only_root()) return;
    if (*args && strcmp(args, "text") != 0) { terminal_writestring("Usage: install [text]\n"); return; }
    if (!*args && gfx_width() && shell_run_program("install", 7, 0)) return;
    if (aode_active()) {        /* its questions would keep the disk from all other programs */
        terminal_writestring("Leave the desktop first: aode exit\n");
        return;
    }
    fs_lock();                  /* no program may touch the disk while it is formatted */
    installer_ask();
    fs_unlock();
}
