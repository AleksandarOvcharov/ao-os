/* more.aob <file>: shows a file a page at a time. Space: next page, Enter: next line, q: quit. */
#include "lines.h"

AO_NEEDS(AO_READ);

void _start(void) {
    if (ao_argc() < 2) {
        ao_println("usage: more.aob <file>");
        ao_exit(2);
    }
    lines_open(ao_argv(1));
    int cols, rows;
    ao_term_size(&cols, &rows);
    int page = rows - 1;
    char line[512];
    int shown = 0;
    while (next_line(line, sizeof line)) {
        ao_println(line);
        if (++shown < page) continue;
        ao_print("-- more (space: page, enter: line, q: quit) --");
        int c;
        do c = ao_getchar(); while (c != ' ' && c != '\n' && cp1251_latin(c) != 'q');
        ao_print("\r                                              \r");
        if (cp1251_latin(c) == 'q') break;
        shown = (c == ' ') ? 0 : page - 1;
    }
    ao_exit(0);
}
