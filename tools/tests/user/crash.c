/* Misbehaving user program: faults on purpose. The kernel must kill only this
 * process and give the shell back.
 *   x86_64-elf-gcc -ffreestanding -nostdlib -O2 -mno-red-zone -mno-sse -Iinclude -e _start \
 *       -Wl,-Ttext-segment=0x200000 -Wl,-z,max-page-size=4096 tools/tests/user/crash.c -o crash.out
 *   build/aobcompile crash.out crash.aob
 * Usage: crash.aob null|kernel|code|exec|noncanon|div|ud|hlt|io|int3|stack|trap
 * Pipeline cases: "crash.aob flood | crash.aob eat" (reader dies) and
 * "crash.aob die | consumer.aob" (writer dies). */
#include "ao.h"

static volatile int zero;

static int recurse(int depth) {
    volatile char frame[512];
    frame[0] = (char)depth;
    return recurse(depth + 1) + frame[0];
}

void _start(void) {
    const char* what = ao_argc() > 1 ? ao_argv(1) : "";

    if (!ao_strcmp(what, "null"))          *(volatile int*)0 = 1;
    else if (!ao_strcmp(what, "kernel"))   *(volatile int*)0x100000 = 1;
    else if (!ao_strcmp(what, "code"))     *(volatile char*)&_start = 0;
    else if (!ao_strcmp(what, "exec")) {
        volatile unsigned char insn = 0xC3;                 /* ret, on the stack */
        ((void (*)(void))(uintptr_t)&insn)();
    }
    else if (!ao_strcmp(what, "noncanon")) *(volatile int*)0x0001000000000000UL = 1;
    else if (!ao_strcmp(what, "div"))      zero = 100 / zero;
    else if (!ao_strcmp(what, "ud"))       __asm__ volatile("ud2");
    else if (!ao_strcmp(what, "hlt"))      __asm__ volatile("hlt");
    else if (!ao_strcmp(what, "io"))       __asm__ volatile("outb %b0, $0x64" : : "a"(0xFE));
    else if (!ao_strcmp(what, "int3"))     __asm__ volatile("int3");
    else if (!ao_strcmp(what, "stack"))    zero = recurse(0);
    else if (!ao_strcmp(what, "trap"))     __asm__ volatile("pushfq; orq $0x100, (%rsp); popfq; nop");
    else if (!ao_strcmp(what, "die")) {
        ao_println("one line before dying");
        *(volatile int*)0 = 1;
    }
    else if (!ao_strcmp(what, "flood")) {
        for (int i = 0; i < 2000; i++) ao_println("flood");
        ao_exit(0);
    }
    else if (!ao_strcmp(what, "eat")) {
        char line[32];
        ao_readline(line, sizeof(line));
        *(volatile int*)0 = 1;
    }

    ao_println("crash: nothing happened");
    ao_exit(0);
}
