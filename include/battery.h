#ifndef BATTERY_H
#define BATTERY_H

/* 1 if the firmware's ACPI tables describe a battery. How full it is cannot be
 * known: that takes running the firmware's own code (AML). */
int battery_present(void);

#endif
