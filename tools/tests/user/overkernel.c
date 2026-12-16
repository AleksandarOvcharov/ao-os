/* Must be REFUSED by the ELF loader: linked on top of the kernel.
 *   x86_64-elf-gcc -ffreestanding -nostdlib -O2 -Iinclude -e _start \
 *       -Wl,-Ttext-segment=0x100000 tools/tests/user/overkernel.c -o overkrnl.elf */
#include "ao.h"
void _start(void) { ao_println("LOADED OVER THE KERNEL"); ao_exit(0); }
