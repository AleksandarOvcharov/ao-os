/* TCP sender against a simulated peer: ordinary transfer, lost segments, lost
 * ACKs, a small window and a window that closes for a while. */
#include "net_host_test.h"
#include "../../kernel/net/transport/tcp/conn.c"
#include "../../kernel/net/transport/tcp/listen.c"
#include "../../kernel/net/transport/tcp/input.c"
#include "../../kernel/net/transport/tcp/output.c"
#include "../../kernel/net/transport/tcp/write.c"
#include "../../kernel/net/transport/tcp/work.c"

net_status_t net_status;
net_config_t net_cfg;

#define TOTAL   200000
#define QUEUE   256
#define PEER_ISN 1000

int neigh_cached_or_request(net_addr_t ip) { (void)ip; return 1; }
static int no_neighbour;
int neigh_cached(net_addr_t ip) { (void)ip; return !no_neighbour; }
int fw_in(int what, net_addr_t from, uint16_t port) { (void)from; (void)port; return !(fw_shut & what); }
int fw_out(int what, net_addr_t to, uint16_t port) { (void)to; (void)port; return !(fw_shut & what); }
net_addr_t net_next_hop(net_addr_t dst) { return dst; }
int net_source(net_addr_t dst, net_addr_t* src) { (void)dst; *src = net_v4(net_cfg.ip); return 1; }

static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ++ticks / 4; }

static uint32_t far_away;        /* ticks until an answer is here */
static struct { uint32_t ack, when; uint16_t win; int syn; } acks[QUEUE];
static int ack_head, ack_tail;
static uint8_t received[TOTAL];
static uint32_t peer_next, peer_got, peer_window;
static int segments, drop_every, drop_ack_every, ack_count, max_flight, window_shut_until;

static int busy_every, sent;     /* the card does not take each of these */
static int dead;                 /* IPv6 leads nowhere; 2: and a router says so */

static void queue_ack(int syn) {
    if (drop_ack_every && !syn && ++ack_count % drop_ack_every == 0) return;
    acks[ack_tail].ack = peer_next;
    acks[ack_tail].win = window_shut_until > (int)ticks ? 0 : (uint16_t)peer_window;
    acks[ack_tail].syn = syn;
    acks[ack_tail].when = ticks + 4 * far_away;
    ack_tail = (ack_tail + 1) % QUEUE;
}

/* The peer: keeps only the next expected bytes (no reassembly), ACKs all. */
int net_transmit(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len) {
    (void)src; (void)dst; (void)proto;
    const uint8_t* t = (const uint8_t*)payload;
    uint32_t seq = net_bswap32(*(const uint32_t*)(t + 4));
    uint8_t off = (uint8_t)((t[12] >> 4) * 4);
    uint32_t n = (uint32_t)(len - off);
    if (dead && !net_is_v4(dst)) {
        if (dead == 2) tcp_unreachable(dst, net_read16(t), net_read16(t + 2), seq);
        return 0;
    }
    if (busy_every && ++sent % busy_every == 0) return -1;
    if (t[13] & TCP_FLAG_SYN) { peer_next = seq + 1; queue_ack(1); return 0; }
    if (!n) return 0;
    tcp_conn_t* c = &tcp_conns[0];
    int flight = (int)(seq + n - c->snd_una);
    if (flight > max_flight) max_flight = flight;
    if (drop_every && ++segments % drop_every == 0) return 0;
    if (seq == peer_next && window_shut_until <= (int)ticks && peer_got + n <= TOTAL) {
        memcpy(received + peer_got, t + off, n);
        peer_got += n;
        peer_next += n;
    }
    queue_ack(0);
    return 0;
}

/* Delivers one queued ACK back into the stack, as a real segment. */
int net_poll(void) {
    if (ack_head == ack_tail || (int32_t)(ticks - acks[ack_head].when) < 0) return 0;
    tcp_conn_t* c = &tcp_conns[0];
    uint8_t t[24] = {0};
    int syn = acks[ack_head].syn;
    uint16_t tcp_len = syn ? 24 : 20;
    *(uint16_t*)(t + 0) = net_bswap16(c->remote_port);
    *(uint16_t*)(t + 2) = net_bswap16(c->local_port);
    *(uint32_t*)(t + 4) = net_bswap32(syn ? PEER_ISN : PEER_ISN + 1);
    *(uint32_t*)(t + 8) = net_bswap32(acks[ack_head].ack);
    t[12] = (uint8_t)((tcp_len / 4) << 4);
    t[13] = (uint8_t)(TCP_FLAG_ACK | (syn ? TCP_FLAG_SYN : 0));
    *(uint16_t*)(t + 14) = net_bswap16(acks[ack_head].win);
    if (syn) { t[20] = 2; t[21] = 4; *(uint16_t*)(t + 22) = net_bswap16(1460); }
    *(uint16_t*)(t + 16) = net_l4_csum(c->remote, c->local, IP_PROTO_TCP, t, tcp_len);
    ack_head = (ack_head + 1) % QUEUE;
    tcp_input(c->remote, c->local, t, tcp_len);
    return 1;
}

static uint8_t data[TOTAL];
static net_host_t peer = { .n = 1 };

static int transfer(uint32_t len, uint32_t window, int drop, int drop_ack) {
    memset(tcp_conns, 0, sizeof(tcp_conns));
    ack_head = ack_tail = segments = ack_count = max_flight = window_shut_until = 0;
    peer_got = 0; peer_window = window; drop_every = drop; drop_ack_every = drop_ack;
    int h = net_tcp_open(&peer, 80);
    if (h < 0) return -100;
    return net_tcp_write(h, data, len);
}

/* The same without ever waiting: what is queued goes by itself, also after closing. */
static int queued(uint32_t len, uint32_t window, int drop, int drop_ack) {
    memset(tcp_conns, 0, sizeof(tcp_conns));
    ack_head = ack_tail = segments = ack_count = max_flight = window_shut_until = 0;
    peer_got = 0; peer_window = window; drop_every = drop; drop_ack_every = drop_ack;
    int h = net_tcp_start(peer.a[0], 80, 5);
    CHECK(h >= 0 && net_tcp_ready(h) == 0 && net_tcp_queue(h, data, 1) == 0);       /* not yet connected */
    net_poll();
    CHECK(net_tcp_ready(h) == NET_READY_OUT);
    uint32_t done = 0;
    for (int i = 0; done < len && i < 100000; i++) {
        int n = net_tcp_queue(h, data + done, len - done < 3000 ? len - done : 3000);
        if (n < 0) return -1;
        done += (uint32_t)n;
        net_poll();
        ticks += 4;
        tcp_tick();
    }
    net_tcp_release(h);
    for (int i = 0; tcp_conns[h].in_use && i < 100000; i++) { ticks += 4; tcp_tick(); }
    return tcp_conns[h].in_use ? -2 : (int)peer_got;
}

int main(void) {
    net_status.driver = NET_DRIVER_NE2000;
    net_cfg.configured = 1;
    net_cfg.ip = 0x0A00020F;
    peer.a[0] = net_v4(0x0A000002);
    for (int i = 0; i < TOTAL; i++) data[i] = (uint8_t)(i * 31 + (i >> 9));

    CHECK(transfer(TOTAL, 65535, 0, 0) == TOTAL);
    CHECK(peer_got == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(max_flight >= 8 * 1460);                        /* really a window, not stop-and-wait */

    CHECK(transfer(TOTAL, 65535, 13, 0) == TOTAL);        /* lost data */
    CHECK(t_memcmp(received, data, TOTAL) == 0);

    /* A card that is busy now and then: neither the connection nor time is lost. */
    uint32_t began = ticks;
    busy_every = 5;
    CHECK(transfer(TOTAL, 65535, 0, 0) == TOTAL);
    CHECK(t_memcmp(received, data, TOTAL) == 0 && ticks - began < 4 * 100);
    busy_every = 1;
    CHECK(net_tcp_write(0, data, 20000) == -1);           /* always: not for ever */
    busy_every = 0;

    CHECK(transfer(TOTAL, 65535, 0, 3) == TOTAL);         /* lost ACKs */
    CHECK(t_memcmp(received, data, TOTAL) == 0);

    CHECK(transfer(20000, 2000, 0, 0) == 20000);          /* window of little over one segment */
    CHECK(max_flight <= 2000 && t_memcmp(received, data, 20000) == 0);

    /* 50 ms away, in pieces as system calls send them: not each has to find out again how much the way carries. */
    far_away = 5;
    began = ticks;
    CHECK(transfer(TOTAL, 65535, 0, 0) == TOTAL);
    uint32_t whole = (ticks - began) / 4;
    began = ticks;
    CHECK(transfer(16384, 65535, 0, 0) == 16384);
    for (uint32_t at = 16384, n; at < TOTAL; at += n) {
        n = TOTAL - at < 16384 ? TOTAL - at : 16384;
        CHECK(net_tcp_write(0, data + at, n) == (int)n);
    }
    uint32_t pieces = (ticks - began) / 4;
    CHECK(t_memcmp(received, data, TOTAL) == 0);
    printf("  %u ticks in one piece, %u in pieces\n", (unsigned)whole, (unsigned)pieces);
    CHECK(pieces < 2 * whole);                            /* at least one way there and back for each */
    far_away = 0;

    CHECK(transfer(1, 65535, 0, 0) == 1);
    CHECK(peer_got == 1);

    /* The window closes right after the handshake and opens two seconds later:
     * probes must keep the connection going. */
    memset(tcp_conns, 0, sizeof(tcp_conns));
    ack_head = ack_tail = segments = 0; peer_got = 0; peer_window = 65535; drop_every = drop_ack_every = 0;
    window_shut_until = 0;
    int h = net_tcp_open(&peer, 80);
    tcp_conns[h].snd_wnd = 0;
    window_shut_until = (int)ticks + 800;
    CHECK(net_tcp_write(h, data, 20000) == 20000);
    CHECK(peer_got == 20000 && t_memcmp(received, data, 20000) == 0);

    /* A peer that stops answering: give up, report it. */
    CHECK(transfer(20000, 65535, 1, 0) == -1);
    CHECK(net_tcp_queue(0, data, 100) == -1 && tcp_conns[0].state == TCP_CLOSED);     /* nothing can follow what got lost */

    CHECK(queued(TOTAL, 65535, 0, 0) == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(max_flight > 3 * 1460 && max_flight <= TCP_TX_SIZE);
    CHECK(queued(TOTAL, 65535, 13, 0) == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(queued(TOTAL, 65535, 0, 3) == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(queued(20000, 2000, 7, 5) == 20000 && t_memcmp(received, data, 20000) == 0);

    /* Connecting without waiting, and nobody there: the next hop does not answer, or nobody behind it. */
    for (int far = 0; far < 2; far++) {
        memset(tcp_conns, 0, sizeof(tcp_conns));
        ack_head = ack_tail = 0;
        no_neighbour = !far;
        CHECK(net_parse_addr("2001:db8::dead", &peer.a[0]));
        dead = 1;
        began = ticks / 4;
        int n = net_tcp_start(peer.a[0], 80, 5);
        for (int i = 0; !net_tcp_ready(n) && i < 5000; i++) { ticks += 4; tcp_tick(); }
        CHECK(net_tcp_ready(n) & NET_READY_ERR);
        uint32_t took = ticks / 4 - began;
        CHECK(far ? took >= 1500 && took < 1520 : took >= 150 && took < 170);
        CHECK(tcp_conns[n].error == (far ? NET_TCP_ERR_TIMEOUT : NET_TCP_ERR_ROUTE));
        net_tcp_release(n);
        CHECK(!tcp_conns[n].in_use);
    }
    no_neighbour = dead = 0;

    /* Over IPv6 the segments are smaller. */
    CHECK(net_parse_addr("2001:db8::2", &peer.a[0]));
    CHECK(transfer(TOTAL, 65535, 13, 0) == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(tcp_conns[0].mss == TCP_MSS6);

    /* The first address leads nowhere: the second is used, after 3 s, or at once if a router says so. */
    for (int told = 0; told < 2; told++) {
        memset(tcp_conns, 0, sizeof(tcp_conns));
        ack_head = ack_tail = 0;
        CHECK(net_parse_addr("2001:db8::dead", &peer.a[0]));
        peer.a[1] = net_v4(0x0A000002);
        peer.n = 2;
        dead = told + 1;
        uint32_t before = ticks / 4;
        int two = net_tcp_open(&peer, 80);
        CHECK(two >= 0 && net_to_v4(peer.a[0]) == 0x0A000002 && net_to_v4(tcp_conns[two].remote) == 0x0A000002);
        CHECK(told ? ticks / 4 - before < 10 : ticks / 4 - before >= 300 && ticks / 4 - before < 320);
    }

    REPORT("net_tcp");
}
