/* Threads, pipes, children with other handles, and the C library: run by tools/tests/qemu_process.py.
 * "process.aob" prints one line per check; with a word after it, it is one of its own children. */
#include "ao.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"

static int failures;
static void check(const char* what, int ok) {
    failures += !ok;
    printf("%s %s\n", what, ok ? "ok" : "FAIL");
}

static int status_of(const char* command) {
    int status = -1, pid = ao_spawn(command);
    return pid > 0 && ao_waitpid(pid, &status, 0) == pid ? status : -1;
}

/* ── What the threads do ── */
static ao_mutex_t mutex;
static ao_condition_t condition;
static volatile int counter, turn;
static char* volatile shared;
static int ends[2];

static int count(void* arg) {
    for (int i = 0; i < 20000; i++) { ao_lock(&mutex); counter++; ao_unlock(&mutex); }
    return (int)(long)arg * 10;
}
static int take_turns(void* arg) {
    int me = (int)(long)arg;
    for (int i = 0; i < 100; i++) {
        ao_lock(&mutex);
        while (turn % 3 != me) ao_condition_wait(&condition, &mutex);
        turn++;
        ao_unlock(&mutex);
        ao_condition_wake(&condition, 3);
    }
    return 0;
}
static int touch(void* arg) {           /* all of them the same new pages, at the same time */
    int good = 1;
    for (int i = 0; i < 200; i++) {
        volatile int* word = (volatile int*)(shared + i * 4096) + (long)arg;
        good &= *word == 0;
        *word = i + 1;
        good &= *word == i + 1;
    }
    return good;
}
static int read_file(void* arg) {       /* likewise, from a mapped file */
    (void)arg;
    for (int i = 0; i < 20000; i++) if (shared[i] != (char)(i * 7)) return 0;
    return 1;
}
static int busy_heap(void* arg) {
    unsigned seed = (unsigned)(long)arg + 1;
    unsigned char* p[20] = { 0 };
    int size[20] = { 0 };
    for (int i = 0; i < 1500; i++) {
        seed = seed * 1103515245 + 12345;
        int k = (int)(seed >> 16) % 20;
        for (int j = 0; j < size[k]; j++) if (p[k][j] != (unsigned char)(k + (long)arg)) return 0;
        size[k] = (int)(seed >> 8) % 3000;
        p[k] = realloc(p[k], (size_t)size[k]);
        if (!p[k] || (uintptr_t)p[k] % 16) return 0;
        memset(p[k], k + (int)(long)arg, (size_t)size[k]);
    }
    for (int k = 0; k < 20; k++) free(p[k]);
    return 1;
}
static int maps(void* arg) {            /* new memory is empty, whoever had the page before */
    (void)arg;
    for (int i = 0; i < 150; i++) {
        long* m = ao_mmap(0, 5 * 4096);
        if ((long)m == -1) return 0;
        for (int k = 0; k < 5 * 512; k += 64) { if (m[k]) return 0; m[k] = -1; }
        if (ao_munmap(m)) return 0;
    }
    return 1;
}
static int read_pipe(void* arg) { return ao_read(ends[0], arg, 5000); }
static int spin(void* arg) { (void)arg; for (;;) { } return 0; }
static int sleep_long(void* arg) { (void)arg; for (;;) ao_sleep_ticks(1000); return 0; }
static int use(void* arg) { (void)arg; while (shared[0] == 1) { } return 0; }
static int fault(void* arg) { *(volatile int*)arg = 1; return 0; }
static int leave(void* arg) { (void)arg; exit(33); }
static int late(void* arg) { (void)arg; ao_sleep_ticks(10); puts("the last one"); return 5; }

/* n threads of run(0), run(1)...: 1 if each gives wanted + its number * step */
static int all(ao_thread_t run, int n, int wanted, int step) {
    int t[8], good = 1, code;
    for (long i = 0; i < n; i++) t[i] = ao_thread_start(run, (void*)i);
    for (int i = 0; i < n; i++) good &= t[i] > 0 && ao_thread_join(t[i], &code) == 0 && code == wanted + i * step;
    return good;
}

static volatile int got_signal;
static void on_signal(int sig) { got_signal = sig; }

/* ── Children ── */
static int child(const char* what) {
    char line[64];
    if (!strcmp(what, "copy")) {        /* input to output, and a word to the errors */
        int n;
        while ((n = ao_read(0, line, sizeof line)) > 0) ao_fwrite(1, line, (uint32_t)n);
        dprintf(2, "copied");
        return 7;
    }
    if (!strcmp(what, "serve")) { puts("serving"); for (;;) ao_sleep_ticks(100); }
    if (!strcmp(what, "share")) {       /* the other side of test_shared() */
        volatile uint32_t* with = ao_shared("test", 8);
        if (with == (void*)-1 || with[0] != 1) return 1;
        with[1] = 0xA0;
        with[0] = 2;
        ao_wake(&with[0], 1);
        return ao_wait(&with[0], 2, 300) == 0 && with[0] == 3 ? 8 : 2;
    }
    if (!strcmp(what, "say")) { ao_print("said"); return 0; }
    if (!strcmp(what, "parent")) return status_of("process.aob say");      /* its child has its output */
    if (!strcmp(what, "closed")) return ao_read(0, line, 1) == -1 && ao_write("x", 1) == -1 ? 9 : 1;
    if (!strcmp(what, "last")) { ao_thread_start(late, 0); ao_thread_exit(6); }
    ao_pipe(ends);
    if (!strcmp(what, "blocked")) { ao_thread_start(sleep_long, 0); ao_thread_start(read_pipe, line); ao_thread_start(spin, 0); ao_sleep_ticks(5); return 21; }
    if (!strcmp(what, "from-thread")) { ao_thread_start(spin, 0); ao_thread_start(leave, 0); ao_read(ends[0], line, 1); }
    if (!strcmp(what, "fault")) { ao_thread_start(spin, 0); ao_thread_start(fault, (void*)8); for (;;) ao_sleep_ticks(100); }
    if (!strcmp(what, "kill")) { for (int i = 0; i < 8; i++) ao_thread_start(i % 2 ? sleep_long : spin, 0); ao_read(ends[0], line, 1); }
    if (!strcmp(what, "stale")) {       /* another processor must not go on with a page that is gone */
        shared = ao_mmap(0, 4096);
        shared[0] = 1;
        ao_thread_start(use, 0);
        ao_sleep_ticks(10);
        ao_munmap(shared);
        ao_sleep_ticks(200);
        return 1;
    }
    return 99;
}

static void test_threads(void) {
    int code, t;
    check("join", all(count, 4, 0, 10) && counter == 80000);
    check("condition", all(take_turns, 3, 0, 0) && turn == 300);
    shared = ao_mmap(0, 200 * 4096);
    check("first-touch", all(touch, 8, 1, 0));
    ao_munmap(shared);
    shared = malloc(20000);
    for (int i = 0; i < 20000; i++) shared[i] = (char)(i * 7);
    ao_write_file("map.dat", shared, 20000);
    free(shared);
    shared = ao_mmap("map.dat", 20000);
    check("mapped-file", all(read_file, 4, 1, 0));
    ao_munmap(shared);
    ao_unlink("map.dat");
    check("malloc", all(busy_heap, 4, 1, 0));
    check("maps", all(maps, 4, 1, 0));

    int many[9];
    for (int i = 0; i < 9; i++) many[i] = ao_thread_start(late, 0);
    int good = many[8] == -1;
    for (int i = 0; i < 8; i++) good &= ao_thread_join(many[i], &code) == 0 && code == 5;
    check("eight-at-most", good && ao_thread_join(many[0], &code) == -1 && ao_thread_join(ao_getpid(), 0) == -1);
    check("thread-elsewhere", syscall(SYS_THREAD_START, 0x100000, 0, 0) == -1);

    uint32_t word = 5;
    int start = ao_uptime();
    check("wait-time", ao_wait(&word, 5, 10) == -2 && ao_uptime() - start >= 9 && ao_wait(&word, 4, 0) == 1);
    check("wait-bad", ao_wait((uint32_t*)0x1000, 0, 1) == -1 && ao_wait((uint32_t*)((char*)&word + 1), 0, 1) == -1 && ao_wake((uint32_t*)0x1000, 1) == -1);

    /* The kernel is about to write there when it goes away: it looks again, and says so */
    char* gone = ao_mmap(0, 8192);
    ao_pipe(ends);
    t = ao_thread_start(read_pipe, gone);
    ao_sleep_ticks(5);
    ao_munmap(gone);
    good = ao_fwrite(ends[1], "hello", 5) == 5;
    check("memory-gone-in-call", ao_thread_join(t, &code) == 0 && good && code == -1);
    /* and the pipe's end is closed while it is used */
    t = ao_thread_start(read_pipe, shared = malloc(5000));
    ao_sleep_ticks(5);
    check("close-in-call", ao_close(ends[0]) == 0 && ao_fwrite(ends[1], "abc", 3) == 3 && ao_thread_join(t, &code) == 0 && code == 3
          && ao_fwrite(ends[1], "x", 1) == -1);
    free(shared);
    ao_close(ends[1]);

    ao_signal(SIGUSR1, on_signal);
    t = ao_thread_start(late, 0);
    ao_kill(ao_getpid(), SIGUSR1);
    check("signal", ao_thread_join(t, &code) == 0 && got_signal == SIGUSR1);

    static const struct { const char* command; int status; } end[] = {
        { "process.aob last", 6 }, { "process.aob blocked", 21 }, { "process.aob from-thread", 33 },
        { "process.aob fault", 142 }, { "process.aob stale", 142 } };
    for (int i = 0; i < 5; i++) {
        int status = status_of(end[i].command);
        check(end[i].command + 12, status == end[i].status);
        if (status != end[i].status) printf("status %d\n", status);
    }
    good = 1;
    for (int i = 0; i < 10; i++) {
        int status, pid = ao_spawn("process.aob kill");
        ao_sleep_ticks((uint64_t)i);
        good &= ao_kill(pid, i % 2 ? SIGKILL : SIGTERM) == 0 && ao_waitpid(pid, &status, 0) == pid && status == 128 + (i % 2 ? SIGKILL : SIGTERM);
    }
    check("kill", good && ao_waitpid(-1, 0, 1) == -1);
}

static void test_pipes(void) {
    int in[2], out[2], err[2], status;
    char text[100];
    ao_pipe(in); ao_pipe(out); ao_pipe(err);
    int pid = ao_spawn_with("process.aob copy", in[0], out[1], err[1]);
    ao_close(in[0]); ao_close(out[1]); ao_close(err[1]);
    static char big[30000], back[30000];
    int sent = 0, got = 0, n;
    for (int i = 0; i < (int)sizeof big; i++) big[i] = (char)(i * 13);
    while (sent < (int)sizeof big) {                    /* more than the pipes hold */
        sent += ao_fwrite(in[1], big + sent, 3000);
        while (got < sent && (n = ao_read(out[0], back + got, sizeof back - (uint32_t)got)) > 0) got += n;
    }
    ao_close(in[1]);
    check("both-ways", pid > 0 && got == sent && !memcmp(big, back, sizeof big) && ao_read(out[0], text, 1) == 0);
    n = ao_read(err[0], text, sizeof text);
    check("errors", n == 6 && !memcmp(text, "copied", 6) && ao_waitpid(pid, &status, 0) == pid && status == 7);
    ao_close(out[0]); ao_close(err[0]);

    ao_pipe(out);
    pid = ao_spawn_with("process.aob parent", -1, out[1], -1);
    ao_close(out[1]);
    n = ao_read(out[0], text, sizeof text);
    check("grandchild", ao_waitpid(pid, &status, 0) == pid && status == 0 && n == 4 && !memcmp(text, "said", 4) && ao_read(out[0], text, 1) == 0);
    ao_close(out[0]);

    ao_write_file("in.txt", "from a file", 11);
    int from = ao_open("in.txt"), to = ao_open_mode("out.txt", AO_O_WRITE);
    pid = ao_spawn_with("process.aob copy", from, to, -1);
    ao_waitpid(pid, &status, 0);
    ao_close(from); ao_close(to);
    from = ao_open("out.txt");
    check("files", ao_read(from, text, 100) == 11 && !memcmp(text, "from a file", 11));
    ao_close(from);
    ao_unlink("in.txt"); ao_unlink("out.txt");

    pid = ao_spawn_with("process.aob closed", -1, -1, -1);
    check("closed", ao_waitpid(pid, &status, 0) == pid && status == 9);
    check("bad-handles", ao_spawn_with("process.aob say", 9, 1, 2) == -1 && ao_pipe((int*)0x1000) == -1 && ao_seek(0, 0, 0) == -1 && ao_close(99) == -1);
    int p[20][2], opened = 0;
    while (opened < 20 && ao_pipe(p[opened]) == 0) opened++;
    for (int i = 0; i < opened; i++) { ao_close(p[i][0]); ao_close(p[i][1]); }
    check("pipes-end", opened == 6 && ao_pipe(p[0]) == 0 && ao_close(p[0][0]) == 0 && ao_close(p[0][1]) == 0);
}

static void test_shared(void) {
    int status;
    volatile uint32_t* mine = ao_shared("test", 10000);
    int empty = 1;
    for (int i = 0; i < 2500; i++) empty &= mine[i] == 0;
    mine[0] = 1;
    int pid = ao_spawn("process.aob share");
    for (int i = 0; i < 5 && mine[0] == 1; i++) ao_wait(&mine[0], 1, 100);
    int seen = mine[0] == 2 && mine[1] == 0xA0;
    ao_sleep_ticks(5);                  /* it sleeps now, or looks before it does */
    mine[0] = 3;
    ao_wake(&mine[0], 1);
    check("shared", empty && seen && ao_waitpid(pid, &status, 0) == pid && status == 8);
    uint32_t* again = ao_shared("test", 4);
    check("shared-twice", again != mine && again[0] == 3 && ao_munmap((void*)mine) == 0 && again[1] == 0xA0);
    check("shared-bigger", ao_shared("test", 20000) == (void*)-1);
    ao_munmap(again);
    again = ao_shared("test", 20000);
    check("shared-gone", again[0] == 0 && ao_munmap(again) == 0);
    check("shared-bad", ao_shared("", 8) == (void*)-1 && ao_shared("x", 0) == (void*)-1 && ao_shared("x", (size_t)-1) == (void*)-1
          && ao_shared("x", 5 << 20) == (void*)-1 && ao_shared((char*)0x1000, 8) == (void*)-1
          && ao_shared("a name that has thirty-two chars", 8) == (void*)-1);
}

static void test_library(int argc, char** argv) {
    char s[80];
    check("main", argc == 1 && !strcmp(argv[0], "process.aob") && !argv[1]);
    int n = snprintf(s, sizeof s, "%d|%5d|%-5d|%05d|%u|%x|%%#", -7, 42, 42, -42, 4000000000u, 0xBEEF);
    check("format-numbers", !strcmp(s, "-7|   42|42   |-0042|4000000000|beef|%#") && n == (int)strlen(s));
    snprintf(s, sizeof s, "%s|%.2s|%4s|%c|%%|%lx|%ld|%p|%*d", "abc", "abc", "z", 'q', 0x123456789abcul, -5000000000l, (void*)0x10, 3, 1);
    check("format-text", !strcmp(s, "abc|ab|   z|q|%|123456789abc|-5000000000|0x10|  1"));
    check("format-cut", snprintf(s, 4, "%s", "abcdef") == 6 && !strcmp(s, "abc") && snprintf(s, 0, "%d", 123) == 3);
    check("format-smallest", snprintf(s, sizeof s, "%d", -2147483647 - 1) == 11 && !strcmp(s, "-2147483648"));
    char* a = malloc(100);
    strcpy(a, "kept");
    a = realloc(a, 100000);
    check("heap", a && !strcmp(a, "kept") && !malloc((size_t)-1) && !calloc((size_t)1 << 40, (size_t)1 << 40));
    int* zero = calloc(1000, 4);
    int empty = 1;
    for (int i = 0; i < 1000; i++) empty &= zero[i] == 0;
    free(a); free(zero); free(0);
    check("calloc", empty);
    strcpy(s, "0123456789");
    memmove(s + 2, s, 5);
    check("strings", !strcmp(s, "0101234789") && atoi(" -12x") == -12 && strchr("abc", 'c')[1] == 0 && !strchr("abc", 'x') && strncmp("abc", "abd", 2) == 0 && strcmp("a", "b") < 0);
}

int main(int argc, char** argv) {
    if (argc > 1) return child(argv[1]);
    test_library(argc, argv);
    test_pipes();
    test_shared();
    test_threads();
    printf("process done, failures: %d\n", failures);
    return failures;
}
