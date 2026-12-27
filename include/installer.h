#ifndef INSTALLER_H
#define INSTALLER_H

#include <stdint.h>
#include "ao/install.h"

/* All of these are for whoever has fs_lock(). */

/* Where AO OS can go, at most INSTALL_MOST. Writes nothing. */
int installer_places(install_place_t* out);

/* Formats that place, copies the system there and restarts: it only returns, with INSTALL_*, if that failed.
 * told is called with each new stage; 0: a program watches installer_state(), and restarts. */
int installer_run(const install_place_t* where, int kind, int desktop, void (*told)(int stage));

/* The same with questions in the terminal, for a computer without a graphics mode. */
void installer_ask(void);

/* These two need no lock. */
install_state_t installer_state(void);
void installer_restart(void);

#endif
