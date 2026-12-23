#include "ao.h"

/* Demonstrates kernel pipes: run as `producer.aob | consumer.aob` in the
 * shell. Reads with ao_readline() exactly as it would from the keyboard -
 * the pipe redirection is transparent. ao_readline() returns -1 once the
 * pipe is empty and the writer has exited (EOF). */
AO_NEEDS(0);

void _start(void) {
    char buf[128];
    int count = 0;
    int n;

    while ((n = ao_readline(buf, sizeof(buf))) >= 0) {
        ao_print("got: ");
        ao_println(buf);
        count++;
    }

    ao_print("consumer received ");
    ao_printint(count);
    ao_println(" lines");
    ao_exit(0);
}
