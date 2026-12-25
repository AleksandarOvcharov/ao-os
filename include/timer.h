#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

#define PIT_FREQUENCY 1193182
#define TIMER_HZ 100

void timer_init(uint32_t frequency);
void timer_check(void);                     /* with interrupts on: another clock if the PIT does not tick */
void timer_tick(void);
uint32_t timer_get_ticks(void);
void timer_wait(uint32_t ticks);

/* Measures time also while interrupts are off and the ticks stand still. Then it has to be asked more often than every 5 ms. */
typedef struct { uint32_t last; int passes; uint32_t began; uint64_t cycles; } stopwatch_t;
stopwatch_t stopwatch_start(void);
int stopwatch_ms(stopwatch_t* t);

#endif
