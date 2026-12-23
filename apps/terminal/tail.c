/* tail.aob [-N] [file]: the last N lines (10, at most 100). Reads standard input without a file. */
#include "lines.h"

#define MAX 100
static char ring[MAX][512];

AO_NEEDS(AO_READ);

void _start(void) {
    int n = 10, arg = 1;
    if (ao_argc() > 1 && ao_argv(1)[0] == '-') {
        n = 0;
        for (const char* p = ao_argv(1) + 1; *p >= '0' && *p <= '9' && n <= MAX; p++) n = n * 10 + (*p - '0');
        arg = 2;
    }
    if (n > MAX) n = MAX;
    lines_open(ao_argv(arg));
    int total = 0;
    if (n > 0)
        while (next_line(ring[total % n], sizeof ring[0])) total++;
    for (int i = total > n ? total - n : 0; i < total; i++) ao_println(ring[i % n]);
    ao_exit(0);
}
