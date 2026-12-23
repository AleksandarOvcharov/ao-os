/* A program's memory: given when it is touched, taken back, somewhere else each time, and nothing beside it.
 * Run by tools/tests/qemu_memory.py, with crash.aob beside it: memory.aob [mb of heap to use] */
#include "ao.h"

#define MB (1024 * 1024)

static char zeros[2 * MB];                  /* more pages than the file has */
static int failures;

static void check(const char* what, int ok) {
    if (!ok) failures++;
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

static int status_of(const char* command) {
    int status = -1, pid = ao_spawn(command);
    return pid > 0 && ao_waitpid(pid, &status, 0) == pid ? status : -1;
}

/* Fills it with something else in each page and looks at it afterwards */
static int use(char* at, size_t size) {
    for (size_t i = 0; i < size; i += 4096) {
        if (*(long*)(at + i)) return 0;     /* not empty: somebody else's */
        *(long*)(at + i) = (long)(i ^ 0x5A5A);
    }
    for (size_t i = 0; i < size; i += 4096) if (*(long*)(at + i) != (long)(i ^ 0x5A5A)) return 0;
    return 1;
}

static int number(const char* s) { int n = 0; while (*s) n = n * 10 + *s++ - 48; return n; }

static int deep(int kb) {
    volatile char frame[1024];
    frame[0] = (char)kb;
    return kb ? deep(kb - 1) + frame[0] - (char)kb : 0;
}

static void on_signal(int sig) { (void)sig; zeros[1 * MB + 4096 * 9] = 1; }

void _start(void) {
    char here;
    const char* what = ao_argc() > 1 ? ao_argv(1) : "";
    if (!ao_strcmp(what, "where"))          /* some bits of the four addresses */
        ao_exit((int)((uintptr_t)&here >> 12 & 3) | (int)((uintptr_t)ao_sbrk(0) >> 12 & 3) << 2 | (int)((uintptr_t)ao_mmap(0, 1) >> 12 & 3) << 4 | (int)((uintptr_t)zeros >> 12 & 3) << 6);
    if (!ao_strcmp(what, "greedy")) {       /* promised to two at once, but there is not enough for both */
        size_t size = 256 * MB;
        char* all;
        while ((all = ao_sbrk((long)size)) == (char*)-1) size -= 4096 * 16;
        ao_sleep_ticks(100);
        for (size_t i = 0; i < size; i += 4096) all[i] = 1;
        ao_sleep_ticks(100);
        ao_exit(0);
    }
    if (!ao_strcmp(what, "below")) *(volatile char*)((uintptr_t)&here - 1 * MB) = 1;
    if (!ao_strcmp(what, "above")) *(volatile char*)(((uintptr_t)&here | 4095) + 1) = 1;
    if (!ao_strcmp(what, "heap"))  *(volatile char*)((uintptr_t)ao_sbrk(4096) + 4096) = 1;
    if (!ao_strcmp(what, "run"))   ((void (*)(void))ao_mmap(0, 4096))();
    if (!ao_strcmp(what, "gone")) { char* m = ao_mmap(0, 4096); m[0] = 1; ao_munmap(m); m[0] = 1; }

    /* Zeroed variables; the kernel reads and writes where the program has not been yet */
    check("bss", zeros[0] == 0 && zeros[sizeof zeros - 1] == 0);
    check("kernel-writes", ao_getcwd(zeros + 4096 * 20 - 1, 100) == 1 && zeros[4096 * 20 - 1] == '/' && zeros[4096 * 20] == 0);
    check("kernel-reads", ao_write_file("zeros.dat", zeros + 1 * MB, 20000) == 0);
    check("kernel-string", ao_open(zeros + 4096 * 40) == -1);
    check("stack", deep(900) == 0);
    check("kernel-past-stack", ao_write_file("x.dat", (char*)((uintptr_t)&here | 4095) - 10, 100) == -1);

    ao_signal(SIGTERM, on_signal);
    ao_kill(ao_getpid(), SIGTERM);
    check("signal", zeros[1 * MB + 4096 * 9] == 1);

    /* The heap */
    size_t size = (size_t)number(what[0] ? what : "8") * MB;
    char* heap = ao_sbrk(0);
    check("heap", ao_sbrk((long)size) == heap && use(heap, size));
    check("heap-too-big", ao_sbrk(900l * MB) == (void*)-1 && ao_sbrk(2000l * MB) == (void*)-1 && ao_sbrk(-900l * MB) == (void*)-1);
    ao_sbrk(-(long)size + 100);
    heap[99] = 7;
    ao_sbrk((long)size - 100);
    check("heap-again", heap[99] == 7 && heap[100] == 0 && *(long*)(heap + 4096) == 0 && ao_sbrk(0) == heap + size);
    ao_sbrk(-(long)size);
    int beyond = ao_open("zeros.dat");
    check("kernel-past-heap", ao_read(beyond, heap, 10) == -1);

    /* Mappings */
    char* m[9];
    int ok = 1;
    for (int i = 0; i < 9; i++) m[i] = ao_mmap(0, 100000);
    for (int i = 0; i < 8; i++) ok = ok && m[i] != (char*)-1 && use(m[i], 100000);
    check("mmap-eight", ok && m[8] == (char*)-1);
    check("munmap", ao_munmap(m[3] + 4096) == -1 && ao_munmap(m[3]) == 0 && ao_munmap(m[3]) == -1 && ao_munmap((void*)0x200000) == -1);
    check("mmap-again", (m[3] = ao_mmap(0, 1 * MB)) != (char*)-1 && use(m[3], 1 * MB));
    for (int i = 0; i < 8; i++) ao_munmap(m[i]);
    check("mmap-bad", ao_mmap(0, 0) == (void*)-1 && ao_mmap(0, ~0ul) == (void*)-1 && ao_mmap(0, 900ul * MB) == (void*)-1
          && ao_mmap("nothing.dat", 10) == (void*)-1 && ao_mmap((const char*)0x1000, 10) == (void*)-1);

    for (int i = 0; i < 20000; i++) zeros[i] = (char)(i * 7);
    ao_write_file("map.dat", zeros, 20000);
    char* file = ao_mmap("map.dat", 5 * 4096 + 10);
    ok = file != (char*)-1;
    for (int i = 19999; ok && i >= 0; i--) ok = file[i] == zeros[i];
    check("mmap-file", ok && file[20000] == 0 && file[5 * 4096 + 9] == 0);
    file[5] = 'x';
    int fd = ao_open("map.dat");
    check("mmap-file-private", ao_read(fd, zeros, 100) == 100 && zeros[5] == 35 && file[5] == 'x');
    ao_munmap(file);
    file = ao_mmap("map.dat", 20000);
    check("mmap-file-kernel", ao_write_file("copy.dat", file, 20000) == 0 && ao_munmap(file) == 0);
    file = ao_mmap("copy.dat", 20000);
    ao_close(fd); ao_unlink("map.dat"); ao_unlink("zeros.dat");
    check("mmap-copy", file[19999] == (char)(19999 * 7));
    ao_unlink("copy.dat");
    check("mmap-file-gone", ao_write(file + 4096, 10) == -1);           /* that page was not read in time */

    /* Not twice at the same place */
    int first = status_of("memory.aob where"), other = 0;
    for (int i = 0; i < 6; i++) other |= first ^ status_of("memory.aob where");
    check("elsewhere", first >= 0 && (other & 3) && (other & 12) && (other & 48) && (other & 192));

    /* What must end a program, and only it */
    static const struct { const char* command; int status; } bad[] = {
        { "memory.aob below", 142 }, { "memory.aob above", 142 }, { "memory.aob heap", 142 }, { "memory.aob run", 142 }, { "memory.aob gone", 142 },
        { "crash.aob null", 142 }, { "crash.aob kernel", 142 }, { "crash.aob code", 142 }, { "crash.aob exec", 142 }, { "crash.aob stack", 142 },
        { "crash.aob noncanon", 141 }, { "crash.aob div", 128 }, { "crash.aob ud", 134 },
    };
    ok = 1;
    for (int i = 0; i < (int)(sizeof bad / sizeof *bad); i++) {
        int s = status_of(bad[i].command);
        if (s != bad[i].status) { ok = 0; ao_println(bad[i].command); }
    }
    check("faults", ok);

    int a = ao_spawn("memory.aob greedy"), b = ao_spawn("memory.aob greedy"), sa = -1, sb = -1;
    ao_waitpid(a, &sa, 0); ao_waitpid(b, &sb, 0);
    check("no-memory", (sa == 142 || sb == 142) && (sa == 0 || sa == 142) && (sb == 0 || sb == 142));
    check("memory-again", ao_sbrk((long)size) == heap && use(heap, size));

    ao_print("memory done, failures: ");
    ao_putchar((char)('0' + failures));
    ao_putchar('\n');
    ao_exit(0);
}
