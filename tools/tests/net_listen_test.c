/* The server side of TCP against a simulated client: handshake, accept, data
 * both ways, backlog, closing, and releasing what a process owned. */
#include "net_host_test.h"
#include "../../kernel/net/transport/tcp/conn.c"
#include "../../kernel/net/transport/tcp/listen.c"
#include "../../kernel/net/transport/tcp/input.c"
#include "../../kernel/net/transport/tcp/output.c"
#include "../../kernel/net/transport/tcp/write.c"
#include "../../kernel/net/transport/tcp/work.c"
#include "../../kernel/net/transport/tcp/read.c"
#include "../../kernel/net/transport/tcp/owner.c"

net_status_t net_status;
net_config_t net_cfg;

#define CLIENT_IP 0x0A000002u
#define ME        0x0A00020Fu

static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ++ticks / 4; }
int neigh_cached_or_request(net_addr_t ip) { (void)ip; return 1; }
int neigh_cached(net_addr_t ip) { (void)ip; return 1; }
int fw_in(int what, net_addr_t from, uint16_t port) { (void)from; (void)port; return !(fw_shut & what); }
int fw_out(int what, net_addr_t to, uint16_t port) { (void)to; (void)port; return !(fw_shut & what); }
net_addr_t net_next_hop(net_addr_t dst) { return dst; }
int net_source(net_addr_t dst, net_addr_t* src) { (void)dst; *src = net_v4(net_cfg.ip); return 1; }

/* The last segment the stack sent. */
static struct { uint8_t flags; uint16_t dport; uint32_t seq, ack, len; uint8_t data[1500]; } out;
static int sent, auto_ack;

int net_transmit(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len) {
    (void)src; (void)dst; (void)proto;
    const uint8_t* t = payload;
    uint8_t off = (uint8_t)((t[12] >> 4) * 4);
    out.dport = net_bswap16(*(const uint16_t*)(t + 2));
    out.seq = net_bswap32(*(const uint32_t*)(t + 4));
    out.ack = net_bswap32(*(const uint32_t*)(t + 8));
    out.flags = t[13];
    out.len = (uint32_t)(len - off);
    if (out.len) memcpy(out.data, t + off, out.len);
    sent++;
    return 0;
}

static void inject(uint16_t sport, uint16_t dport, uint8_t flags, uint32_t seq, uint32_t ack,
                   const char* data) {
    uint8_t t[24 + 64] = {0};
    uint16_t dlen = data ? (uint16_t)strlen(data) : 0;
    uint16_t hdr = (flags & TCP_FLAG_SYN) ? 24 : 20;
    *(uint16_t*)(t + 0) = net_bswap16(sport);
    *(uint16_t*)(t + 2) = net_bswap16(dport);
    *(uint32_t*)(t + 4) = net_bswap32(seq);
    *(uint32_t*)(t + 8) = net_bswap32(ack);
    t[12] = (uint8_t)((hdr / 4) << 4);
    t[13] = flags;
    *(uint16_t*)(t + 14) = net_bswap16(65000);
    if (flags & TCP_FLAG_SYN) { t[20] = 2; t[21] = 4; *(uint16_t*)(t + 22) = net_bswap16(1400); }
    if (dlen) memcpy(t + hdr, data, dlen);
    *(uint16_t*)(t + 16) = net_l4_csum(net_v4(CLIENT_IP), net_v4(ME), IP_PROTO_TCP, t, (uint16_t)(hdr + dlen));
    tcp_input(net_v4(CLIENT_IP), net_v4(ME), t, (uint16_t)(hdr + dlen));
}

/* While the stack waits, the client acknowledges whatever was sent last. */
static uint16_t ack_sport;
int net_poll(void) {
    static int busy;
    if (!auto_ack || busy || !(out.len || (out.flags & TCP_FLAG_FIN))) return 0;
    busy = 1;
    uint32_t next = out.seq + out.len + ((out.flags & TCP_FLAG_FIN) ? 1 : 0);
    out.len = 0;
    out.flags = 0;
    inject(ack_sport, 80, TCP_FLAG_ACK, 5001, next, 0);
    busy = 0;
    return 1;
}

/* SYN, SYN-ACK, ACK. Returns the server's initial sequence number. */
static uint32_t handshake(uint16_t sport) {
    inject(sport, 80, TCP_FLAG_SYN, 5000, 0, 0);
    uint32_t iss = out.seq;
    inject(sport, 80, TCP_FLAG_ACK, 5001, iss + 1, 0);
    return iss;
}

/* Time passes, with nobody in the kernel. */
static void pass(int n) {
    while (n--) { ticks += 4; net_poll(); tcp_tick(); }
}

static void reset_all(void) {
    memset(tcp_conns, 0, sizeof(tcp_conns));
    memset(tcp_listeners, 0, sizeof(tcp_listeners));
    memset(&out, 0, sizeof(out));
    sent = auto_ack = 0;
}

int main(void) {
    char buf[64];
    net_status.driver = NET_DRIVER_NE2000;
    net_cfg.configured = 1;
    net_cfg.ip = ME;

    /* Nobody listening: reset. */
    inject(4000, 80, TCP_FLAG_SYN, 5000, 0, 0);
    CHECK(out.flags & TCP_FLAG_RST);

    int l = net_tcp_listen(80, 7);

    /* What the firewall refuses gets no answer at all, but a connection that is there goes on. */
    fw_shut = FW_TCP;
    memset(&out, 0, sizeof(out));
    int quiet = sent;
    inject(4000, 80, TCP_FLAG_SYN, 5000, 0, 0);
    inject(4000, 81, TCP_FLAG_ACK, 5000, 0, 0);
    CHECK(sent == quiet && !tcp_conns[0].in_use);
    CHECK(net_tcp_start(net_v4(CLIENT_IP), 80, 7) == NET_TCP_ERR_DENIED && sent == quiet);
    fw_shut = 0;
    handshake(3999);
    fw_shut = FW_TCP;
    int old = net_tcp_accept(l, 5);
    inject(3999, 80, TCP_FLAG_ACK, 5001, out.seq + 1, "on");
    CHECK(net_tcp_read(old, buf, sizeof(buf), 5) == 2);
    fw_shut = 0;
    tcp_abort(&tcp_conns[old]);
    CHECK(l >= 0);
    CHECK(net_tcp_listen(80, 8) == NET_TCP_ERR_IN_USE);
    CHECK(net_tcp_accept(l, 5) == NET_TCP_ERR_TIMEOUT);

    inject(4000, 80, TCP_FLAG_SYN, 5000, 0, 0);
    CHECK(out.flags == (TCP_FLAG_SYN | TCP_FLAG_ACK) && out.ack == 5001 && out.dport == 4000);
    uint32_t iss = out.seq;
    inject(4000, 80, TCP_FLAG_SYN, 5000, 0, 0);                 /* SYN-ACK lost */
    CHECK(out.flags == (TCP_FLAG_SYN | TCP_FLAG_ACK) && out.seq == iss);
    CHECK(net_tcp_accept(l, 5) == NET_TCP_ERR_TIMEOUT);         /* not established yet */

    inject(4000, 80, TCP_FLAG_ACK | TCP_FLAG_PSH, 5001, iss + 1, "hello");  /* ACK with data */
    int h = net_tcp_accept(l, 5);
    CHECK(h >= 0);
    CHECK(net_tcp_owned(h, 7) && !net_tcp_owned(h, 8));
    CHECK(tcp_conns[h].mss == 1400);
    CHECK(net_tcp_read(h, buf, sizeof(buf), 5) == 5 && t_memcmp(buf, "hello", 5) == 0);

    /* What nobody sent cannot have arrived: neither the byte after the last, nor half the numbers away. */
    uint32_t una = tcp_conns[h].snd_una;
    inject(4000, 80, TCP_FLAG_ACK, 5006, una + 1, 0);
    inject(4000, 80, TCP_FLAG_ACK, 5006, una + 0x80000000u, 0);
    CHECK(tcp_conns[h].snd_una == una);

    auto_ack = 1;
    ack_sport = 4000;
    CHECK(net_tcp_write(h, "world", 5) == 5);
    auto_ack = 0;

    inject(4000, 80, TCP_FLAG_ACK | TCP_FLAG_FIN, 5006, tcp_conns[h].snd_nxt, "bye");
    CHECK(net_tcp_read(h, buf, sizeof(buf), 5) == 3);           /* data before the FIN */
    CHECK(net_tcp_read(h, buf, sizeof(buf), 5) == -1);
    net_tcp_release(h);
    CHECK(!net_tcp_owned(h, 7) && tcp_conns[h].state == TCP_LAST_ACK && out.flags & TCP_FLAG_FIN);
    pass(120);                                                  /* nobody answers: once more, then enough */
    CHECK(tcp_conns[h].in_use);
    pass(100);
    CHECK(!tcp_conns[h].in_use);

    /* The backlog holds TCP_BACKLOG connections; accept takes the oldest. */
    reset_all();
    l = net_tcp_listen(80, 7);
    for (int i = 0; i < TCP_BACKLOG; i++) handshake((uint16_t)(4000 + i));
    int before = sent;
    inject(4100, 80, TCP_FLAG_SYN, 5000, 0, 0);
    CHECK(sent == before);                                      /* dropped, not reset */
    h = net_tcp_accept(l, 5);
    CHECK(h >= 0 && tcp_conns[h].remote_port == 4000);

    /* A half-open connection is given up after a while. */
    inject(4101, 80, TCP_FLAG_SYN, 5000, 0, 0);
    CHECK(out.flags == (TCP_FLAG_SYN | TCP_FLAG_ACK));
    ticks += 4 * (SYN_RCVD_TICKS + 1);
    reap(l);
    for (int i = 0; i < TCP_MAX_CONNS; i++)
        CHECK(!tcp_conns[i].in_use || tcp_conns[i].remote_port != 4101);

    /* The process ends: listener and every connection are reset and freed. */
    memset(&out, 0, sizeof(out));
    net_tcp_release_owner(7, 0);
    CHECK(out.flags & TCP_FLAG_RST);
    for (int i = 0; i < TCP_MAX_CONNS; i++) CHECK(!tcp_conns[i].in_use);
    CHECK(!net_tcp_listener_owned(l, 7));
    CHECK(net_tcp_accept(l, 5) == -1);

    /* A reset counts only at the expected sequence number. */
    reset_all();
    l = net_tcp_listen(80, 7);
    handshake(4000);
    h = net_tcp_accept(l, 5);
    inject(4000, 80, TCP_FLAG_RST, 9999, 0, 0);
    CHECK(tcp_conns[h].state == TCP_ESTABLISHED && !tcp_conns[h].reset);
    inject(4000, 80, TCP_FLAG_RST, 5001, 0, 0);
    CHECK(tcp_conns[h].state == TCP_CLOSED && tcp_conns[h].reset);

    /* A polite release closes with FIN and waits for the answer. */
    reset_all();
    l = net_tcp_listen(80, 7);
    handshake(4000);
    h = net_tcp_accept(l, 5);
    auto_ack = 1;
    ack_sport = 4000;
    net_tcp_release_owner(7, 1);
    pass(2);
    CHECK(tcp_conns[h].state == TCP_FIN_WAIT_2);
    inject(4000, 80, TCP_FLAG_ACK | TCP_FLAG_FIN, 5001, tcp_conns[h].snd_nxt, 0);
    pass(1);
    CHECK(!tcp_conns[h].in_use);

    /* A peer that waits for room for 1440 bytes hears of it, also if our own segments are smaller. */
    reset_all();
    l = net_tcp_listen(80, 7);
    handshake(4000);
    h = net_tcp_accept(l, 5);
    tcp_conns[h].mss = 1220;
    tcp_conns[h].rx_count = TCP_RX_SIZE - 1376;
    before = sent;
    CHECK(net_tcp_read(h, buf, sizeof(buf), 5) == 64 && sent == before);
    CHECK(net_tcp_read(h, buf, sizeof(buf), 5) == 64 && sent == before + 1);

    /* What a program that never waits sees. */
    reset_all();
    l = net_tcp_listen(80, 7);
    CHECK(net_tcp_listener_ready(l) == 0 && net_tcp_listener_ready(l + 1) == NET_READY_ERR);
    inject(4000, 80, TCP_FLAG_SYN, 5000, 0, 0);
    CHECK(net_tcp_listener_ready(l) == 0);
    inject(4000, 80, TCP_FLAG_ACK, 5001, out.seq + 1, 0);
    CHECK(net_tcp_listener_ready(l) == NET_READY_IN);
    h = net_tcp_accept(l, 5);
    CHECK(net_tcp_listener_ready(l) == 0 && net_tcp_ready(h) == NET_READY_OUT);
    static uint8_t big[TCP_TX_SIZE + 100];
    for (int i = 0; i < (int)sizeof big; i++) big[i] = (uint8_t)(i * 7);
    CHECK(net_tcp_queue(h, big, sizeof big) == TCP_TX_SIZE);    /* as much as there is room for */
    CHECK(net_tcp_queue(h, big, 1) == 0 && net_tcp_ready(h) == 0);
    auto_ack = 1;
    pass(20);
    CHECK(!tcp_conns[h].queued && net_tcp_ready(h) == NET_READY_OUT);
    inject(4000, 80, TCP_FLAG_ACK, 5001, tcp_conns[h].snd_nxt, "hi");
    CHECK(net_tcp_ready(h) == (NET_READY_IN | NET_READY_OUT));
    CHECK(net_tcp_read(h, buf, sizeof(buf), 0) == 2 && net_tcp_read(h, buf, sizeof(buf), 0) == 0);

    /* Closed with something queued: it goes out first, then the goodbye. */
    auto_ack = 0;
    CHECK(net_tcp_queue(h, "last", 4) == 4);
    net_tcp_release(h);
    CHECK(out.len == 4 && t_memcmp(out.data, "last", 4) == 0 && !(out.flags & TCP_FLAG_FIN));
    auto_ack = 1;
    net_poll();
    CHECK(tcp_conns[h].state == TCP_FIN_WAIT_1 && !tcp_conns[h].queued);
    CHECK(net_tcp_ready(TCP_MAX_CONNS) == NET_READY_ERR && net_tcp_queue(TCP_MAX_CONNS, "x", 1) == -1);

    /* The peer is gone: the queue gives up, and says so. */
    reset_all();
    l = net_tcp_listen(80, 7);
    handshake(4000);
    h = net_tcp_accept(l, 5);
    net_tcp_queue(h, "x", 1);
    pass(6000);
    CHECK(net_tcp_ready(h) == (NET_READY_IN | NET_READY_ERR) && net_tcp_queue(h, "x", 1) == -1);

    REPORT("net_listen");
}
