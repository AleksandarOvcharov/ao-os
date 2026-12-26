#ifndef POWER_H
#define POWER_H

#include <stdint.h>

/* With interrupts off. They return if the firmware does not say how, or if it takes a moment. */
void acpi_power_off(void);
void acpi_reset(void);

/* What means "off" for the two control registers, from the firmware's program (the table DSDT). 0: it does not say. */
int acpi_off_kinds(const uint8_t* table, uint32_t len, int kinds[2]);

#endif
