/* TLS connections one after another and at once:  tls.aob <address> <port that gives tickets> <port that does not> */
#include "ao.h"
#include "ao/thread.h"

AO_NEEDS(AO_NET);

#define MOST    16              /* TLS_MAX_CONNS */
#define THREADS 8
#define REPEAT  4000            /* the server sends back what it got so often */

static int failures;

static void check(const char* what, int ok) {
    if (!ok) failures++;
    ao_print(what);
    ao_println(ok ? " ok" : " FAIL");
}

static uint16_t port(int arg) {
    int n = 0;
    for (const char* p = ao_argv(arg); *p; p++) n = n * 10 + *p - '0';
    return (uint16_t)n;
}

/* 1 = a resumed session, 0 = a new one: the server says it. -1 = no answer, or a wrong one. */
static int talk(int sock, int number) {
    char word[4] = { 'a', 'o', (char)('A' + number), '\n' }, in[2000], how = 0;
    int got = 0, n;
    if (sock < 0 || ao_send(sock, word, 4) != 4) return -1;
    while ((n = ao_recv(sock, in, sizeof in)) > 0)
        for (int i = 0; i < n; i++, got++) {
            if (!got) how = in[i];
            else if (in[i] != word[(got - 1) & 3]) return -1;
        }
    return n == 0 && got == 1 + 4 * REPEAT ? how == 'R' : -1;
}

/* Five connections one after another: how long until each is open, in the middle, in ms. All must be as wanted. */
static void one_by_one(const char* what, int to, int resumed) {
    int good = 1, took = 0;
    for (int i = 0; i < 5; i++) {
        int start = ao_uptime(), sock = ao_tls_connect(ao_argv(1), port(to));
        took += ao_uptime() - start;
        good &= talk(sock, i) == resumed;
        ao_sockclose(sock);
    }
    check(what, good);
    ao_print("  ms each: "); ao_printint(took * 2); ao_print("\n");
}

static int visitor(void* number) {
    int sock = ao_tls_connect(ao_argv(1), port(3)), how = talk(sock, (int)(long)number);
    ao_sockclose(sock);
    return how;
}

void _start(void) {
    static char why[128];
    one_by_one("new sessions", 3, 0);
    int first = ao_tls_connect(ao_argv(1), port(2));
    check("the first is new", talk(first, 0) == 0);
    ao_sockclose(first);
    one_by_one("resumed sessions", 2, 1);

    int sock[MOST], good = 1, start = ao_uptime();
    for (int i = 0; i < MOST; i++) good &= (sock[i] = ao_tls_connect(ao_argv(1), port(2))) >= 0;
    check("sixteen are open", good);
    ao_print("  ms: "); ao_printint((ao_uptime() - start) * 10); ao_print("\n");
    check("no more", ao_tls_connect(ao_argv(1), port(2)) < 0 && ao_tls_error(why, sizeof why) > 0 && ao_strcmp(why, "too many TLS connections") == 0);
    for (int i = MOST - 1; i >= 0; i--) good &= talk(sock[i], i) >= 0;
    check("each has its own answer", good);
    for (int i = 0; i < MOST; i++) ao_sockclose(sock[i]);

    int thread[THREADS], how;
    good = 1;
    start = ao_uptime();
    for (int i = 0; i < THREADS; i++) good &= (thread[i] = ao_thread_start(visitor, (void*)(long)i)) >= 0;
    for (int i = 0; i < THREADS; i++) good &= ao_thread_join(thread[i], &how) == 0 && how == 0;
    check("threads that all want one", good);
    ao_print("  ms: "); ao_printint((ao_uptime() - start) * 10); ao_print("\n");

    ao_print("failures: ");
    ao_printint(failures);
    ao_println(" of tls");
    ao_exit(failures);
}
