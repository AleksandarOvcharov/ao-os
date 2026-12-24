#ifndef ACPI_H
#define ACPI_H

#include <stdint.h>

/* The firmware's table with this name of 4 letters, whole and with a right checksum, or 0. */
const uint8_t* acpi_find(const char* name, uint32_t* length);
/* The same for a name that several have: number nth from 0 on. "DSDT" has only 0. */
const uint8_t* acpi_find_nth(const char* name, int nth, uint32_t* length);

#endif
