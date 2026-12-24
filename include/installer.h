#ifndef INSTALLER_H
#define INSTALLER_H

#include <stdint.h>

// Installer status codes
#define INSTALLER_OK 0
#define INSTALLER_NO_DISK -1
#define INSTALLER_WRITE_ERROR -2
#define INSTALLER_READ_ERROR -3
#define INSTALLER_UNSUPPORTED -4
#define INSTALLER_CANCELLED -5

// Installer functions
int installer_run(void);

#endif
