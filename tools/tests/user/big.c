/* Fills so many MB with something else in each page, and looks whether all of it is still there: big.aob MB. Run by
 * tools/tests/qemu_big.py. */
#include "ao.h"

#define MB 1048576ull
#define PIECE 1000

void _start(void) {
    int left = 0, wrong = 0, n = 0;
    uint64_t *piece[8], size[8], number = 1;
    for (const char* s = ao_argc() > 1 ? ao_argv(1) : ""; *s; s++) left = left * 10 + *s - '0';
    ao_printint(left);
    for (; left > 0 && n < 8; n++, left -= PIECE) {
        size[n] = (left < PIECE ? (uint64_t)left : PIECE) * MB / 8;
        piece[n] = ao_mmap(0, size[n] * 8);
        if (piece[n] == (void*)-1) { ao_println(" MB: big done, no memory"); ao_exit(1); }
        for (uint64_t i = 0; i < size[n]; i += 512, number++) {
            wrong += piece[n][i] || piece[n][i + 511];      /* new memory is empty */
            piece[n][i] = number;
            piece[n][i + 511] = ~number;
        }
    }
    number = 1;
    for (int k = 0; k < n; k++)
        for (uint64_t i = 0; i < size[k]; i += 512, number++) wrong += piece[k][i] != number || piece[k][i + 511] != ~number;
    ao_println(wrong || left > 0 ? " MB: big done, failed" : " MB: big done, failures: 0");
    ao_exit(0);
}
