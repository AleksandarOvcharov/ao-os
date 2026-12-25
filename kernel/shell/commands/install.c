/* install: runs the installer and loads the new disk. */
#include "commands_internal.h"

void cmd_install(void) {
    if (only_root()) return;
    if (aode_active()) {        /* nothing else may run while the disk is formatted */
        terminal_writestring("Leave the desktop first: aode exit\n");
        return;
    }

    fs_lock();                  /* no program may touch the disk while it is formatted */
    int result = installer_run();
    
    // Reinitialize filesystem to reload from freshly formatted disk
    if (result == 0) {
        terminal_writestring("\nReinitializing filesystem...\n");
        fs_init();
        terminal_writestring("Filesystem reloaded.\n");
    }
    fs_unlock();
}
