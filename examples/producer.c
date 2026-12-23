#include "ao.h"

/* Demonstrates kernel pipes: run as `producer.aob | consumer.aob` in the
 * shell. Uses ao_println() completely normally - no pipe-aware API to
 * learn, the redirection is transparent (see process_t.stdout_pipe). */
AO_NEEDS(0);

void _start(void) {
    ao_println("apple");
    ao_println("banana");
    ao_println("cherry");
    ao_exit(0);
}
