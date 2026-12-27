/* aode: starts and leaves the desktop, and sets whether it starts at boot. */
#include "commands_internal.h"

void cmd_aode(const char* args) {
    if (strcmp(args, "boot on") == 0 || strcmp(args, "boot off") == 0) {
        int on = args[6] == 'n';
        if (aode_set_boot(on) != 0) terminal_writestring("Could not write /etc/aode.cfg\n");
        else terminal_writestring(on ? "The desktop will start at boot.\n" : "The desktop will not start at boot.\n");
    } else if (strcmp(args, "exit") == 0) {
        if (aode_active()) aode_quit();
        else terminal_writestring("The desktop is not running.\n");
    } else if (*args) {
        terminal_writestring("Usage: aode [exit|boot on|boot off]\n");
    } else if (aode_active()) {
        terminal_writestring("The desktop is already running.\n");
    } else if (aode_start() != 0) {
        terminal_writestring("The desktop needs a graphics mode, about 1 MB of free memory and /bin/aode.aob.\n");
    }
}
