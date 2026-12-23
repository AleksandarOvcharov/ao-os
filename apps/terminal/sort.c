/* sort.aob [-r] [file]: prints the lines in order (-r: backwards). Reads standard input without a file. */
#include "lines.h"

#define MAX_LINES 4096
#define LINE 256

static char* lines[MAX_LINES];

AO_NEEDS(AO_READ);

void _start(void) {
    int reverse = ao_argc() > 1 && ao_strcmp(ao_argv(1), "-r") == 0;
    lines_open(ao_argv(1 + reverse));

    char* heap = (char*)ao_sbrk(0);
    int n = 0;
    char line[LINE];
    while (n < MAX_LINES && next_line(line, sizeof line)) {
        size_t len = ao_strlen(line) + 1;
        char* copy = (char*)ao_sbrk((long)len);
        if (copy == (char*)-1) break;
        ao_memcpy(copy, line, len);
        lines[n++] = copy;
    }
    (void)heap;

    for (int i = 1; i < n; i++) {            /* insertion sort: fine for a few thousand lines */
        char* x = lines[i];
        int j = i - 1;
        while (j >= 0 && (reverse ? ao_strcmp(lines[j], x) < 0 : ao_strcmp(lines[j], x) > 0)) {
            lines[j + 1] = lines[j];
            j--;
        }
        lines[j + 1] = x;
    }
    for (int i = 0; i < n; i++) ao_println(lines[i]);
    ao_exit(0);
}
