/* SYS_INSTALL: what the graphical installer asks (include/ao/install.h) */
#include "installer.h"
#include "../syscall/syscall_internal.h"
#include "fs.h"
#include "klog.h"

_Static_assert(sizeof(install_place_t) == 7 * 4 + 24, "no hidden bytes go to a program");

int sys_install(int what, uint64_t a, uint64_t b) {
    install_place_t places[INSTALL_MOST], where;
    if (fs_user() != 0) return -1;
    switch (what) {
        case INSTALL_PLACES: {
            fs_lock();
            int n = installer_places(places);
            fs_unlock();
            return copy_to_user(a, places, (uint64_t)n * sizeof *places) == 0 ? n : -1;
        }
        case INSTALL_RUN: {
            if (copy_from_user(&where, a, sizeof where) != 0) return INSTALL_REFUSED;
            fs_lock();                          /* nobody else touches the disk; the desktop goes on without it */
            klog_only_serial(1);
            int r = installer_run(&where, (int)(b & 15), (b & INSTALL_DESKTOP) != 0, 0);
            klog_only_serial(0);
            fs_unlock();
            return r;
        }
        case INSTALL_STATE: {
            install_state_t s = installer_state();
            return copy_to_user(a, &s, sizeof s);
        }
        case INSTALL_RESTART: installer_restart(); return 0;
    }
    return -1;
}
