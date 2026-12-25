/* Several processors, run inside AO OS by qemu_smp.py: "smp.aob <children>" prints one line per check. */
#include "ao.h"

static int failures;

static void check(const char* name, int ok) {
    if (!ok) failures++;
    ao_print(name);
    ao_println(ok ? " ok" : " FAIL");
}

/* Only computing, no calls: the same work each time, and a known result. */
static uint32_t work(int rounds) {
    volatile uint32_t x = 1;
    for (int i = 0; i < rounds * 100000; i++) x = x * 1664525 + 1013904223;
    return x;
}

static int spawn(const char* what, int n) {
    char line[40], number[12];
    ao_strcpy(line, "smp.aob ");
    ao_strcpy(line + ao_strlen(line), what);
    ao_strcpy(line + ao_strlen(line), " ");
    ao_itoa(n, number);
    ao_strcpy(line + ao_strlen(line), number);
    return ao_spawn(line);
}

static int number(const char* s) {
    int n = 0;
    while (*s) n = n * 10 + *s++ - '0';
    return n;
}

/* Ticks until this many children have each done the work; -1 if one did it wrong. */
static int together(int children, int rounds) {
    int start = ao_uptime(), status, good = 1;
    for (int i = 0; i < children; i++) good = spawn("work", rounds) > 0 && good;
    for (int i = 0; i < children; i++) good = ao_waitpid(-1, &status, 0) > 0 && status == (int)(work(1) & 63) && good;
    return good ? ao_uptime() - start : -1;
}

/* Two of these hand a number to each other, without the kernel. If they run at the same time that takes a moment; if they
 * take turns, one does no more than one step before the other has to come. No clock could tell that on a busy computer. */
#define STEPS 20000
static int meet(int me) {
    volatile int* number = ao_shared("smp-meet", 4096);
    if ((long)number == -1) return 2;
    int end = ao_uptime() + 1500;
    while (*number < STEPS) {
        for (int i = 0; i < 10000000 && *number < STEPS; i++) if (*number % 2 == me) ++*number;
        if (ao_uptime() > end) return 1;
    }
    return 0;
}

/* A bit of everything that others do at the same time: files, memory, sleep, children. */
static int busy(int n) {
    char name[] = "/tmp/smp0", data[600], back[600];
    name[8] = (char)('0' + n);
    for (int round = 0; round < 12; round++) {
        for (int i = 0; i < (int)sizeof data; i++) data[i] = (char)('a' + (i * 7 + round + n) % 26);
        if (ao_write_file(name, data, sizeof data) != 0) return 1;
        int fd = ao_open(name), got = 0, more;
        while (fd >= 0 && (more = ao_read(fd, back + got, (uint32_t)(sizeof back - got))) > 0) got += more;
        if (fd < 0 || ao_close(fd) != 0 || got != (int)sizeof back) return 2;
        for (int i = 0; i < got; i++) if (back[i] != data[i]) return 3;

        volatile uint32_t* p = ao_sbrk(20 * 4096);
        if ((long)p == -1) return 4;
        for (int i = 0; i < 20 * 1024; i++) if (p[i]) return 5;             /* new memory is empty: nobody else's */
        for (int i = 0; i < 20 * 1024; i++) p[i] = (uint32_t)(i ^ n);
        if (round % 3 == 0) ao_sleep_ticks(1);
        for (int i = 0; i < 20 * 1024; i++) if (p[i] != (uint32_t)(i ^ n)) return 6;
        if ((long)ao_sbrk(-20 * 4096) == -1) return 7;

        int status, child = spawn("exit", 40 + round);
        if (child > 0 && (ao_waitpid(child, &status, 0) != child || status != 40 + round)) return 8;
        if (child <= 0) ao_sleep_ticks(2);                                   /* the table is full */
    }
    return ao_unlink(name) == 0 ? 0 : 9;
}

void _start(void) {
    const char* what = ao_argc() > 2 ? ao_argv(1) : "";
    int n = ao_argc() > 1 ? number(ao_argv(ao_argc() - 1)) : 1, status;
    if (ao_strcmp(what, "exit") == 0) ao_exit(n);
    if (ao_strcmp(what, "busy") == 0) ao_exit(busy(n));
    if (ao_strcmp(what, "meet") == 0) ao_exit(meet(n));
    if (ao_strcmp(what, "work") == 0) { work(n); ao_exit((int)(work(1) & 63)); }

    /* Work that takes about a second alone */
    int start = ao_uptime(), rounds = 1;
    for (; ao_uptime() - start < 30; rounds++) work(1);
    rounds *= 3;
    int one = together(1, rounds), all = together(n, rounds);
    check("computing", one > 0 && all > 0);
    ao_print("ticks: 1 child "); ao_printint(one);
    ao_print(", all "); ao_printint(all); ao_print("\n");

    int good = 1;
    if (n > 1) {
        volatile int* number = ao_shared("smp-meet", 4096);
        good = (long)number != -1 && spawn("meet", 0) > 0 && spawn("meet", 1) > 0;
        for (int i = 0; i < 2; i++) good = ao_waitpid(-1, &status, 0) > 0 && status == 0 && good;
        ao_print("steps: "); ao_printint(*number); ao_print("\n");
        check("same time", good);
    }

    good = 1;
    for (int i = 0; i < 6; i++) good = spawn("busy", i) > 0 && good;
    for (int i = 0; i < 6; i++) {
        good = ao_waitpid(-1, &status, 0) > 0 && good;
        if (status) { ao_print("busy gave "); ao_printint(status); ao_print("\n"); good = 0; }
    }
    check("everything at once", good);

    /* Killed while they run, on whichever processor; their memory is given to the next ones */
    good = 1;
    for (int round = 0; round < 25; round++) {
        int a = spawn("work", 100000), b = spawn("busy", 7), c = spawn("work", 100000);
        if (round % 3) ao_sleep_ticks((uint64_t)(round % 3));
        good = a > 0 && b > 0 && c > 0 && ao_kill(a, SIGKILL) == 0 && good;
        ao_kill(b, SIGKILL);                                                 /* may have ended */
        good = ao_kill(c, SIGTERM) == 0 && good;
        good = ao_waitpid(a, &status, 0) == a && status == 128 + SIGKILL && good;
        good = ao_waitpid(b, &status, 0) == b && good;
        good = ao_waitpid(c, &status, 0) == c && status == 128 + SIGTERM && good;
    }
    check("kill", good && ao_waitpid(-1, &status, 1) == -1);

    ao_print("smp done, failures: "); ao_putchar((char)('0' + failures)); ao_putchar('\n');
    ao_exit(failures);
}
