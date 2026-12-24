#ifndef SPEAKER_H
#define SPEAKER_H

#include <stdint.h>

/* hz: 20 to 20000. It ends by itself, also when the program that wanted it is gone. */
void speaker_beep(int hz, uint32_t ticks);
void speaker_tick(void);        /* from the clock's interrupt */

#endif
