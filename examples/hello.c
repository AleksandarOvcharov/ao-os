/* The first program: hello.aob [name] */
#include "ao.h"
#include "stdio.h"

AO_NEEDS(0);            /* no files, no network, no other programs */

int main(int argc, char** argv) {
    printf("Hello, %s!\n", argc > 1 ? argv[1] : "world");
    return 0;
}
