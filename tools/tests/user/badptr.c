/* Hostile user program: hands the kernel pointers it must refuse.
 * Build as ELF (read-only text/rodata matter for the output-buffer checks):
 *   x86_64-elf-gcc -ffreestanding -nostdlib -O2 -mno-red-zone -mno-sse \
 *       -Iinclude -e _start -Wl,-z,max-page-size=4096 tools/tests/user/badptr.c -o badptr.elf
 * Every line it prints must end in "ok". */
#include "ao.h"

static const char rodata[64] = "read-only";

static void check(const char* what, int ok) {
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

#define KERNEL_ADDR   0x100000UL
/* Same page-table indices as a mapped buffer, but not a canonical address. */
#define NONCANONICAL(p) ((uint64_t)(p) | 0x0001000000000000UL)

void _start(void) {
    char buf[64];
    check("sysinfo-valid", ao_sysinfo(buf, sizeof(buf)) > 0);
    check("print-kernel", syscall(SYS_PRINT, KERNEL_ADDR, 0, 0) == -1);
    check("write-kernel", syscall(SYS_WRITE, KERNEL_ADDR, 16, 0) == -1);
    check("write-wrap", syscall(SYS_WRITE, (uint64_t)buf, 0xFFFFFFFFUL, 0) == -1);
    check("sysinfo-kernel", syscall(SYS_SYSINFO, KERNEL_ADDR, 32, 0) == -1);
    check("sysinfo-rodata", syscall(SYS_SYSINFO, (uint64_t)rodata, 32, 0) == -1);
    check("sysinfo-code", syscall(SYS_SYSINFO, (uint64_t)&_start, 32, 0) == -1);
    check("waitpid-kernel", syscall(SYS_WAITPID, 1, KERNEL_ADDR, 1) == -1);
    check("open-kernel", syscall(SYS_OPEN, KERNEL_ADDR, 0, 0) == -1);
    check("print-noncanon", syscall(SYS_PRINT, NONCANONICAL(buf), 0, 0) == -1);
    check("sysinfo-noncanon", syscall(SYS_SYSINFO, NONCANONICAL(buf), 32, 0) == -1);
    /* This program has no children: every PID, its own included, is refused. */
    int foreign = 0;
    for (int pid = 0; pid < 64; pid++)
        if (ao_waitpid(pid, 0, 1) != -1) foreign++;
    check("waitpid-foreign", foreign == 0);
    ao_println("badptr done");
    ao_exit(0);
}
