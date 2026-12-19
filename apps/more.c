/* more.aob <file>: shows a file a page at a time. Space: next page, Enter: next line, q: quit. */
#include "lines.h"

#define PAGE 22

void _start(void) {
    if (ao_argc() < 2) {
        ao_println("usage: more.aob <file>");
        ao_exit(2);
    }
    lines_open(ao_argv(1));
    char line[512];
    int shown = 0;
    while (next_line(line, sizeof line)) {
        ao_println(line);
        if (++shown < PAGE) continue;
        ao_print("-- more (space: page, enter: line, q: quit) --");
        int c;
        do c = ao_getchar(); while (c != ' ' && c != '\n' && c != 'q' && c != 'Q');
        ao_print("\r                                              \r");
        if (c == 'q' || c == 'Q') break;
        shown = (c == ' ') ? 0 : PAGE - 1;
    }
    ao_exit(0);
}
