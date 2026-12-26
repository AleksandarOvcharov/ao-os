/* How much gets done when several programs do the same at once:  scale.aob <programs> [address, TLS port, TCP port]
 * One line for each kind of work: what all of them did in a billion cycles of the processors' clock. For "python tools/tests/qemu_smp.py speed". */
#include "ao.h"
#include "ao/thread.h"

#define KINDS 7
#define MOST  16
#define BILLIONS 6

static const char* const kinds[KINDS] = { "compute", "read", "getpid", "pipe", "memory", "tls", "tcp" };

typedef struct {
    volatile int ready;
    volatile uint64_t begin;
    volatile uint32_t done[MOST];
} board_t;

static int number(const char* s) {
    int n = 0;
    while (*s) n = n * 10 + *s++ - '0';
    return n;
}

/* The system's own clock is late when a hypervisor is. */
static uint64_t cycles(void) {
    uint32_t lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return (uint64_t)hi << 32 | lo;
}

static uint64_t ends;                                   /* when it is over */
static int going(void) { return cycles() < ends; }

static uint32_t compute(void) {
    uint32_t n = 0;
    volatile uint32_t x = 1;
    for (; going(); n++) for (int i = 0; i < 100000; i++) x = x * 1664525 + 1013904223;
    return n;
}

/* KB of a file of its own, 64 KB large, over and over */
static uint32_t read_file(int me) {
    static char buf[16384];
    char name[] = "/scale0";
    name[6] = (char)('a' + me);
    int fd = ao_open(name);
    uint32_t n = 0;
    while (going()) {
        int got = ao_read(fd, buf, sizeof buf);
        if (got < 0) return 0;
        n += (uint32_t)got / 1024;
        if (got < (int)sizeof buf) ao_seek(fd, 0, 0);
    }
    return n;
}

static uint32_t getpid(void) {
    uint32_t n = 0;
    for (; going(); n += 100) for (int i = 0; i < 100; i++) ao_getpid();
    return n;
}

static uint32_t pipe(void) {
    int ends[2];
    char c = 0;
    uint32_t n = 0;
    if (ao_pipe(ends) != 0) return 0;
    for (; going(); n += 10) for (int i = 0; i < 10; i++) if (ao_fwrite(ends[1], &c, 1) != 1 || ao_read(ends[0], &c, 1) != 1) return 0;
    return n;
}

/* Pages taken, written and given back */
static uint32_t memory(void) {
    uint32_t n = 0;
    for (; going(); n += 16) {
        char* p = ao_sbrk(16 * 4096);
        if ((long)p == -1) return 0;
        for (int i = 0; i < 16; i++) p[i * 4096] = 1;
        ao_sbrk(-16 * 4096);
    }
    return n;
}

/* KB from a server that sends without end */
static uint32_t receive(int sock) {
    static char buf[16384];
    uint32_t n = 0;
    while (sock >= 0 && going()) {
        int got = ao_recv(sock, buf, sizeof buf);
        if (got <= 0) return 0;
        n += (uint32_t)got;
    }
    ao_sockclose(sock);
    return n / 1024;
}

static void child(int kind, int me) {
    board_t* b = ao_shared("scale", sizeof(board_t));
    int sock = kind == 5 ? ao_tls_connect(ao_argv(3), (uint16_t)number(ao_argv(4))) : kind == 6 ? ao_connect_host(ao_argv(3), (uint16_t)number(ao_argv(4))) : -1;
    __sync_fetch_and_add(&b->ready, 1);
    while (!b->begin) ao_sleep_ticks(1);
    ends = b->begin + BILLIONS * 1000000000ull;
    b->done[me] = kind == 0 ? compute() : kind == 1 ? read_file(me) : kind == 2 ? getpid() : kind == 3 ? pipe() : kind == 4 ? memory() : receive(sock);
    ao_exit(0);
}

static char* add(char* to, const char* s) { ao_strcpy(to, s); return to + ao_strlen(to); }

void _start(void) {
    if (ao_argc() > 2 && ao_argv(1)[0] >= 'A') child(ao_argv(1)[0] - 'A', number(ao_argv(2)));
    int programs = ao_argc() > 1 ? number(ao_argv(1)) : 1;
    board_t* b = ao_shared("scale", sizeof(board_t));
    static char file[65536];
    for (int i = 0; i < programs; i++) {
        char name[] = "/scale0";
        name[6] = (char)('a' + i);
        ao_write_file(name, file, sizeof file);
    }
    for (int kind = 0; kind < (ao_argc() > 4 ? KINDS : 5); kind++) {
        ao_memset((void*)b, 0, sizeof *b);
        for (int i = 0; i < programs; i++) {
            char line[80], digits[12], *to = add(line, "/scale.aob ");
            *to++ = (char)('A' + kind);
            *to++ = ' ';
            ao_itoa(i, digits);
            to = add(to, digits);
            if (kind > 4) { to = add(to, " "); to = add(to, ao_argv(2)); to = add(to, " "); add(to, ao_argv(kind - 2)); }
            if (ao_spawn(line) < 0) ao_println("no program");
        }
        while (b->ready < programs) ao_sleep_ticks(1);
        ao_sleep_ticks(5);
        b->begin = cycles();
        int status;
        uint32_t all = 0;
        for (int i = 0; i < programs; i++) ao_waitpid(-1, &status, 0);
        for (int i = 0; i < programs; i++) all += b->done[i];
        ao_print(kinds[kind]); ao_print(" "); ao_printint((int)(all / BILLIONS)); ao_print("\n");
    }
    for (int i = 0; i < programs; i++) {
        char name[] = "/scale0";
        name[6] = (char)('a' + i);
        ao_unlink(name);
    }
    ao_println("scale done");
    ao_exit(0);
}
