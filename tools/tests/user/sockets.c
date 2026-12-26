/* Several connections at once, without waiting for any:  sockets.aob <address> <echo port> <silent port> <closed port> [how many, else 10] */
#include "ao.h"

AO_NEEDS(AO_NET);

#define MOST 40
#define EACH 30000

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

static char byte(int who, int at) { return (char)(at * 7 + (at >> 8) + who * 31); }

/* Each sends its own bytes and gets them back, all at the same time. */
static int echoes(const ao_addr_t* to, int many) {
    ao_poll_t list[MOST];
    int sent[MOST] = {0}, got[MOST] = {0}, open = many, most = 0;
    static char buf[4000];
    for (int i = 0; i < many; i++) {
        list[i] = (ao_poll_t){ .sock = ao_connect_start(to, port(2)), .want = AO_POLL_OUT };
        if (list[i].sock < 0 || ao_nonblocking(list[i].sock) != 0) return 1;
    }
    while (open) {
        if (ao_poll(list, many, 2000) <= 0) return 2;
        int busy = 0;
        for (int i = 0; i < many; i++) {
            if (list[i].sock < 0) continue;
            if (list[i].ready & AO_POLL_ERR) return 3;
            if (list[i].ready & AO_POLL_OUT) {
                int n = EACH - sent[i] < (int)sizeof buf ? EACH - sent[i] : (int)sizeof buf;
                for (int k = 0; k < n; k++) buf[k] = byte(i, sent[i] + k);
                n = ao_send(list[i].sock, buf, (uint32_t)n);
                if (n < 0 && n != AO_NET_TIMEOUT) return 4;
                if (n > 0) sent[i] += n;
                list[i].want = sent[i] == EACH ? AO_POLL_IN : AO_POLL_IN | AO_POLL_OUT;
            }
            if (list[i].ready & AO_POLL_IN) {
                int n = ao_recv(list[i].sock, buf, sizeof buf);
                if (n <= 0) return 5;
                for (int k = 0; k < n; k++) if (buf[k] != byte(i, got[i] + k)) return 6;
                got[i] += n;
            }
            if (got[i] && got[i] < EACH) busy++;
            if (got[i] == EACH) { ao_sockclose(list[i].sock); list[i].sock = -1; open--; }
        }
        if (busy > most) most = busy;
    }
    return most > 1 ? 0 : 7;
}

static int near(int ticks, int wanted) { return ticks >= wanted && ticks < wanted + 60; }

void _start(void) {
    ao_addr_t to[2];
    char c;
    if (ao_lookup(ao_argv(1), to) < 1) { ao_println("failures: no address"); ao_exit(1); }
    int bad = echoes(&to[0], ao_argc() > 5 ? port(5) : 10);
    if (bad) { ao_print("echoes gave "); ao_printint(bad); ao_print("\n"); }
    check("many at once", bad == 0);

    /* The times of one that is silent */
    int quiet = ao_connect_host(ao_argv(1), port(3)), start = ao_uptime();
    check("a time to receive", quiet >= 0 && ao_sock_option(quiet, AO_RECV_TIMEOUT, 50) == 0 &&
          ao_recv(quiet, &c, 1) == AO_NET_TIMEOUT && near(ao_uptime() - start, 50));
    ao_poll_t one = { .sock = quiet, .want = AO_POLL_IN };
    start = ao_uptime();
    check("a time to poll", ao_poll(&one, 1, 80) == 0 && one.ready == 0 && near(ao_uptime() - start, 80));
    ao_nonblocking(quiet);
    start = ao_uptime();
    check("not waiting", ao_recv(quiet, &c, 1) == AO_NET_TIMEOUT && ao_poll(&one, 1, 0) == 0 && near(ao_uptime() - start, 0));

    /* It does not read either: only so much is taken, and poll says so. */
    static char zeros[4096];
    int taken = 0, n = 0, room = 1;
    for (int i = 0; i < 3000 && room; i++) {
        while ((n = ao_send(quiet, zeros, sizeof zeros)) > 0) taken += n;
        one.want = AO_POLL_OUT;
        room = ao_poll(&one, 1, 200);
    }
    check("a full one", n == AO_NET_TIMEOUT && !room && taken > 8192);
    ao_sock_option(quiet, AO_SEND_TIMEOUT, 50);
    do start = ao_uptime(); while ((n = ao_send(quiet, zeros, sizeof zeros)) > 0);      /* the other computer may have found more room */
    check("a time to send", n == AO_NET_TIMEOUT && near(ao_uptime() - start, 50));
    start = ao_uptime();
    check("closing does not wait", ao_sockclose(quiet) == 0 && near(ao_uptime() - start, 0) && ao_recv(quiet, &c, 1) == AO_NET_ERR);

    int listener = ao_listen(8081), udp = ao_udp_open(0);
    ao_poll_t both[2] = { { .sock = listener, .want = AO_POLL_IN }, { .sock = udp, .want = AO_POLL_IN | AO_POLL_OUT } };
    ao_nonblocking(listener);
    ao_nonblocking(udp);
    ao_addr_t from;
    uint16_t p;
    start = ao_uptime();
    check("others", ao_accept(listener, 0) == AO_NET_TIMEOUT && ao_recv_from(udp, &c, 1, &from, &p) == AO_NET_TIMEOUT &&
          ao_poll(both, 2, 100) == 1 && !both[0].ready && both[1].ready == AO_POLL_OUT && near(ao_uptime() - start, 0));

    one = (ao_poll_t){ .sock = ao_connect_start(&to[0], port(4)), .want = AO_POLL_OUT };
    check("nobody there", one.sock >= 0 && ao_poll(&one, 1, 2000) == 1 && one.ready == AO_POLL_ERR && ao_send(one.sock, "x", 1) == AO_NET_ERR);

    /* What is not right */
    ao_poll_t wrong = { .sock = 0x305, .want = AO_POLL_IN };
    check("mistakes", ao_poll(&wrong, 1, 100) == 1 && wrong.ready == AO_POLL_ERR && ao_poll(&one, 0, 0) == AO_NET_ERR &&
          ao_poll(&one, AO_POLL_MAX + 1, 0) == AO_NET_ERR && syscall(SYS_POLL, 0x100000, 1, 0) == AO_NET_ERR &&
          syscall(SYS_CONNECTSTART, 0x100000, 80, 0) == AO_NET_ERR && ao_sock_option(listener, 9, 1) == AO_NET_ERR &&
          ao_sock_option(0x305, AO_RECV_TIMEOUT, 1) == AO_NET_ERR && ao_sock_option(-1, AO_RECV_TIMEOUT, 1) == AO_NET_ERR);

    ao_print("failures: ");
    ao_printint(failures);
    ao_println(" of sockets");
    ao_exit(failures);
}
