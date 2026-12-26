/* Everything at once, for a while:  stress.aob <seconds> <programs> [address, TCP port, TLS port of servers that send back what they get]
 * That many programs at a time do one kind of work each for a second or two, and look whether every byte is right.
 * For "python tools/tests/qemu_smp.py stress". */
#include "ao.h"
#include "ao/thread.h"

#define TURN 150                /* ticks that one works */
#define ENDLESS 999     /* instead of a number: until it is ended, however late that comes */
#define SHARED_FILE 5000        /* larger than a page, so in several pieces */

static uint32_t seed;
static uint32_t any(uint32_t below) { seed = seed * 1664525 + 1013904223; return (seed >> 8) % below; }

static int number(const char* s) {
    int n = 0;
    while (*s) n = n * 10 + *s++ - '0';
    return n;
}

static char* add(char* to, const char* s) { ao_strcpy(to, s); return to + ao_strlen(to); }
static char* add_number(char* to, int n) { ao_itoa(n, to); return to + ao_strlen(to); }

static int ends;                                /* the tick */
static int going(void) { return ao_uptime() < ends; }

static int same(const char* p, int n, char c) {
    for (int i = 0; i < n; i++) if (p[i] != c) return 0;
    return 1;
}

static int spawn(const char* what, int n) {
    char line[40];
    add_number(add(add(add(line, "/stress.aob "), what), " "), n);
    return ao_spawn(line);
}

/* A file of its own, written in pieces and read in others; and one that all write and read, whole each time. */
static int files(void) {
    int me = ao_getpid();
    static char data[20000], back[26000];
    char name[24], other[24];
    add_number(add(name, "/tmp/s"), me);
    add_number(add(other, "t"), me);
    while (going()) {
        int size = 1 + (int)any(sizeof data), at = 0, n;
        for (int i = 0; i < size; i++) data[i] = (char)any(256);
        int fd = ao_open_mode(name, AO_O_WRITE);
        while (fd >= 0 && at < size) {
            n = 1 + (int)any(7000);
            if (n > size - at) n = size - at;
            if (ao_fwrite(fd, data + at, (uint32_t)n) != n) return 1;
            at += n;
        }
        if (ao_close(fd) != 0) return 2;
        fd = ao_open(name);
        for (int round = 0; round < 3; round++) {
            if (ao_seek(fd, 0, 0) != 0) return 3;
            for (at = 0; at < size; at += n)
                if ((n = ao_read(fd, back + at, 1 + any(6000))) <= 0) return 4;
            if (at != size || ao_read(fd, back, 1) != 0) return 4;
            for (int i = 0; i < at; i++) if (back[i] != data[i]) return 5;
        }
        if (ao_close(fd) != 0) return 6;

        ao_memset(data, 'a' + (int)any(26), SHARED_FILE);
        if (any(4) == 0 && ao_write_file("/tmp/shared", data, SHARED_FILE) != 0) return 7;
        fd = ao_open("/tmp/shared");
        if (fd >= 0 && (ao_read(fd, back, SHARED_FILE) != SHARED_FILE || !same(back, SHARED_FILE, back[0]))) return 8;
        ao_close(fd);
        if (any(3) == 0) {
            if (ao_rename(name, other) != 0 || ao_open(name) >= 0) return 9;
            char moved[24];
            add_number(add(moved, "/tmp/t"), me);
            if (ao_unlink(moved) != 0 || ao_open(moved) >= 0) return 10;
        }
    }
    ao_unlink(name);
    return 0;
}

/* Numbered bytes through a pipe, from one thread to another. */
static int way[2];
static int writer(void* unused) {
    (void)unused;
    static char out[3000];
    uint8_t next = 0;
    uint32_t mine = seed + 1;
    while (going()) {
        mine = mine * 1664525 + 1013904223;
        int n = 1 + (int)((mine >> 8) % sizeof out);
        for (int i = 0; i < n; i++) out[i] = (char)next++;
        if (ao_fwrite(way[1], out, (uint32_t)n) != n) return 1;
    }
    return ao_close(way[1]);
}

static int pipes(void) {
    static char in[3000];
    uint8_t next = 0;
    int n, code;
    if (ao_pipe(way) != 0) return 1;
    int t = ao_thread_start(writer, 0);
    if (t < 0) return 2;
    while ((n = ao_read(way[0], in, 1 + any(sizeof in))) > 0)
        for (int i = 0; i < n; i++) if ((uint8_t)in[i] != next++) return 3;
    return n != 0 || ao_thread_join(t, &code) != 0 || code ? 4 : 0;
}

/* One thread maps memory, another looks at it: after it is unmapped and something else is there, no processor may still
 * see the old pages. They wait for each other in the kernel, without a time, so a lost wake-up stops them. */
static volatile uint32_t turn;
static int* volatile page;
static volatile int expected, wrong;

static void pass(uint32_t to) {
    turn = to;
    ao_wake(&turn, 1);
    while (turn == to) ao_wait(&turn, to, 0);
}

static int looker(void* unused) {
    (void)unused;
    for (;;) {
        while (turn == 0) ao_wait(&turn, 0, 0);
        if (turn == 2) return 0;
        for (int i = 0; i < 4; i++) {
            if (page[i * 1024] != (i ? 0 : expected)) wrong = 1;
            page[i * 1024 + 1] = 7;             /* must not show up in the next one */
        }
        turn = 0;
        ao_wake(&turn, 1);
    }
}

static int memory(void) {
    int code, t = ao_thread_start(looker, 0);
    if (t < 0) return 1;
    for (int n = 1; n < 2000 && going() && !wrong; n++) {
        page = ao_mmap(0, 4 * 4096);
        if ((long)page == -1) return 2;
        for (int i = 0; i < 4; i++) if (page[i * 1024 + 1]) return 3;
        page[0] = expected = n;
        pass(1);
        if (page[1025] != 7 || ao_munmap(page) != 0) return 4;
        char* heap = ao_sbrk(8 * 4096);
        if ((long)heap == -1) return 5;
        for (int i = 0; i < 8; i++) { if (heap[i * 4096]) return 6; heap[i * 4096] = 1; }
        ao_sbrk(-8 * 4096);
    }
    turn = 2;
    ao_wake(&turn, 1);
    return ao_thread_join(t, &code) != 0 || wrong ? 7 : 0;
}

/* Programs with threads that end, or are ended in the middle of something. */
static int spin(void* unused) { (void)unused; for (;;) ao_getpid(); }

static int children(void) {
    while (going()) {
        int status, code = 1 + (int)any(100), a = spawn("exit", code), b = spawn("spin", 0), c = spawn("files", ENDLESS), d = spawn("pipes", ENDLESS);
        if (any(2)) ao_sleep_ticks(any(4));
        if (b > 0) ao_kill(b, SIGKILL);
        if (c > 0) ao_kill(c, SIGTERM);
        if (d > 0) ao_kill(d, SIGKILL);
        int pid[] = { a, b, c, d }, want[] = { code, 128 + SIGKILL, 128 + SIGTERM, 128 + SIGKILL };
        for (int i = 0; i < 4; i++) {
            if (pid[i] <= 0) continue;
            int got = ao_waitpid(pid[i], &status, 0);
            char left[24];                      /* the file that it had no time to remove, under either name */
            add_number(add(left, "/tmp/s"), pid[i]);
            ao_unlink(left);
            left[5] = 't';
            ao_unlink(left);
            if (got == pid[i] && status == want[i]) continue;
            ao_print("child "); ao_printint(i); ao_print(" gave "); ao_printint(status); ao_print("\n");
            return 1;
        }
    }
    return 0;
}

static volatile int came;
static void count(int sig) { (void)sig; came++; }

/* Its child answers each signal with one; none is lost, and each ends a sleep. */
static int answer(void) {
    int seen = 0;
    ao_signal(SIGUSR1, count);
    ao_fwrite(1, "x", 1);                       /* the handler is there */
    for (;;) {
        while (came == seen) ao_sleep_ticks(1);
        seen++;
        ao_fwrite(1, "y", 1);
    }
}

static int signals(void) {
    int status, ends_[2];
    char c;
    if (ao_pipe(ends_) != 0) return 1;
    int child = ao_spawn_with("/stress.aob answer 0", -1, ends_[1], -1);
    if (child < 0) return 0;                    /* no room just now */
    if (ao_read(ends_[0], &c, 1) != 1) return 2;
    while (going()) if (ao_kill(child, SIGUSR1) != 0 || ao_read(ends_[0], &c, 1) != 1 || c != 'y') return 3;
    ao_kill(child, SIGKILL);
    return ao_waitpid(child, &status, 0) == child && status == 128 + SIGKILL ? 0 : 4;
}

static int why(int code) {
    char text[100];
    ao_tls_error(text, sizeof text);
    ao_print("TLS says: "); ao_print(text); ao_print("\n");
    return code;
}

/* What the server sends back is what it got. */
static int talk(int tls, const char* host, int port) {
    static char out[9000], in[9000];
    while (going()) {
        int sock = tls ? ao_tls_connect(host, (uint16_t)port) : ao_connect_host(host, (uint16_t)port);
        if (sock < 0) {
            if (sock == AO_NET_ERR || tls) return why(1);
            ao_sleep_ticks(5);
            continue;
        }
        for (int round = 0; round < 4; round++) {
            int n = 1 + (int)any(sizeof out), got = 0, more;
            for (int i = 0; i < n; i++) out[i] = (char)any(256);
            if (ao_send(sock, out, (uint32_t)n) != n) return why(2);
            while (got < n && (more = ao_recv(sock, in + got, (uint32_t)(n - got))) > 0) got += more;
            if (got != n) return why(3);
            for (int i = 0; i < n; i++) if (in[i] != out[i]) return 4;
        }
        if (any(4) && ao_sockclose(sock) != 0) return 5;
        else if (!any(3)) return 0;             /* or the system closes it */
    }
    return 0;
}

static const char* const kinds[] = { "files", "pipes", "memory", "children", "signals", "files", "tcp", "tls" };

static int work(const char* what, int n) {
    seed = (uint32_t)(ao_getpid() * 7919 + n);
    ends = n == ENDLESS ? 0x7FFFFFFF : ao_uptime() + TURN;
    if (ao_strcmp(what, "exit") == 0) return n;
    if (ao_strcmp(what, "spin") == 0) { ao_thread_start(spin, 0); spin(0); }
    if (ao_strcmp(what, "answer") == 0) return answer();
    if (ao_strcmp(what, "files") == 0) return files();
    if (ao_strcmp(what, "pipes") == 0) return pipes();
    if (ao_strcmp(what, "memory") == 0) return memory();
    if (ao_strcmp(what, "children") == 0) return children();
    if (ao_strcmp(what, "signals") == 0) return signals();
    return talk(what[1] == 'l', ao_argv(3), number(ao_argv(4)));
}

void _start(void) {
    if (ao_argv(1)[0] > '9') ao_exit(work(ao_argv(1), number(ao_argv(2))));
    int until = ao_uptime() + 100 * number(ao_argv(1)), programs = number(ao_argv(2)), pids[32], kind[32], status, failures = 0, done = 0, next = 0;
    int nkinds = ao_argc() > 5 ? 8 : 6;
    for (int i = 0; i < programs; i++) pids[i] = 0;
    for (int running = 0;;) {
        for (int i = 0; i < programs && ao_uptime() < until && !failures; i++) {
            if (pids[i] > 0) continue;
            char line[80], *to;
            kind[i] = next++ % nkinds;
            to = add_number(add(add(add(line, "/stress.aob "), kinds[kind[i]]), " "), i);
            if (kind[i] > 5) add(add(add(add(to, " "), ao_argv(3)), " "), ao_argv(kind[i] - 2));
            pids[i] = ao_spawn(line);
            running += pids[i] > 0;
        }
        if (!running) break;
        int pid = ao_waitpid(-1, &status, 0);
        for (int i = 0; i < programs; i++) {
            if (pids[i] != pid) continue;
            pids[i] = 0;
            running--;
            done++;
            if (status) { failures++; ao_print(kinds[kind[i]]); ao_print(" gave "); ao_printint(status); ao_print("\n"); }
        }
    }
    ao_unlink("/tmp/shared");
    ao_print("stress done, turns: "); ao_printint(done); ao_print(", failures: "); ao_printint(failures); ao_print("\n");
    ao_exit(failures);
}
