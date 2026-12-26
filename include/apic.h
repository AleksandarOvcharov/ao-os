#ifndef APIC_H
#define APIC_H

#include <stdint.h>

#define APIC_INIT  0x500                    /* to apic_send(), or a vector */
#define APIC_START 0x600                    /* | the number of the page to start in */
#define APIC_NMI   0x400                    /* an interrupt that nobody can turn off */

int  apic_enable(void);                     /* on the processor that asks: 0, or -1 if it has none */
uint32_t apic_id(void);
void apic_send(uint32_t to, uint32_t what);
void apic_done(void);                       /* an interrupt from here has been dealt with */
uint32_t apic_steps(void);                  /* of its timer in a tick. Takes 6 ticks. */
void apic_tick_start(uint32_t steps, int vector);   /* 0 steps: no more ticks */

int  apic_timer_start(void);                /* ticks instead of the PIT: 0, or -1. Takes up to 2 seconds. */
void apic_timer_done(void);                 /* a tick has been dealt with */
int  apic_timer_count(uint32_t* count);     /* 1 when it is in use, with where it is in the tick */

#endif
