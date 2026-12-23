#ifndef APIC_H
#define APIC_H

#include <stdint.h>

int  apic_timer_start(void);                /* ticks instead of the PIT: 0, or -1. Takes up to 2 seconds. */
void apic_timer_done(void);                 /* a tick has been dealt with */
int  apic_timer_count(uint32_t* count);     /* 1 when it is in use, with where it is in the tick */

#endif
