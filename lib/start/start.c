/* Where a program with main() begins. One that has a _start of its own does not get this. */
#include "ao.h"
#include "stdlib.h"

int main(int argc, char** argv);

void exit(int code) { for (;;) ao_exit(code); }

void _start(void) {
    static char* argv[AO_ARGV_MAX + 1];
    for (int i = 0; i < ao_argc(); i++) argv[i] = (char*)ao_argv(i);
    exit(main(ao_argc(), argv));
}
