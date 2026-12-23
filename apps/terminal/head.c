/* head.aob [-N] [file]: the first N lines (10). Reads standard input without a file. */
#include "lines.h"

AO_NEEDS(AO_READ);

void _start(void) {
    int n = 10, arg = 1;
    if (ao_argc() > 1 && ao_argv(1)[0] == '-') {
        n = 0;
        for (const char* p = ao_argv(1) + 1; *p >= '0' && *p <= '9'; p++) n = n * 10 + (*p - '0');
        arg = 2;
    }
    lines_open(ao_argv(arg));
    char line[512];
    while (n-- > 0 && next_line(line, sizeof line)) ao_println(line);
    ao_exit(0);
}
