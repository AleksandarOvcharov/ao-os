/* wc.aob [file]: lines, words and characters. Reads standard input without a file. */
#include "lines.h"

static void number(int v, const char* what) {
    char text[16];
    ao_itoa(v, text);
    ao_print(text);
    ao_print(what);
}

AO_NEEDS(AO_READ);

void _start(void) {
    lines_open(ao_argv(1));
    char line[512];
    int lines = 0, words = 0, chars = 0;
    while (next_line(line, sizeof line)) {
        lines++;
        chars += utf8_count(line, (int)ao_strlen(line));
        for (int i = 0, in = 0; line[i]; i++) {
            int space = line[i] == ' ' || line[i] == '\t';
            if (!space && !in) words++;
            in = !space;
        }
    }
    number(lines, " lines, ");
    number(words, " words, ");
    number(chars, " characters\n");
    ao_exit(0);
}
