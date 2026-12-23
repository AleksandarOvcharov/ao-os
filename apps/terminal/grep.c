/* grep.aob <text> [file]: prints the lines that contain text. Reads standard input without a file. */
#include "lines.h"

static int contains(const char* s, const char* pat) {
    for (; *s; s++) {
        const char *a = s, *b = pat;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return 1;
    }
    return 0;
}

AO_NEEDS(AO_READ);

void _start(void) {
    if (ao_argc() < 2) {
        ao_println("usage: grep.aob <text> [file]");
        ao_exit(2);
    }
    lines_open(ao_argv(2));
    char line[512];
    int found = 0;
    while (next_line(line, sizeof line))
        if (contains(line, ao_argv(1))) { ao_println(line); found = 1; }
    ao_exit(found ? 0 : 1);
}
