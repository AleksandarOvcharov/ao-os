/* TCP sender against a simulated peer: ordinary transfer, lost segments, lost
 * ACKs, a small window and a window that closes for a while. */
#include "net_host_test.h"
#include "../../kernel/net/transport/tcp/conn.c"
#include "../../kernel/net/transport/tcp/listen.c"
#include "../../kernel/net/transport/tcp/input.c"
#include "../../kernel/net/transport/tcp/output.c"
#include "../../kernel/net/transport/tcp/write.c"

net_status_t net_status;
net_config_t net_cfg;

#define TOTAL   200000
#define QUEUE   256
#define PEER_ISN 1000

int arp_cached_or_request(uint32_t ip) { (void)ip; return 1; }
uint32_t ip_next_hop(uint32_t dst) { return dst; }

static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ++ticks / 4; }

static struct { uint32_t ack; uint16_t win; int syn; } acks[QUEUE];
static int ack_head, ack_tail;
static uint8_t received[TOTAL];
static uint32_t peer_next, peer_got, peer_window;
static int segments, drop_every, drop_ack_every, ack_count, max_flight, window_shut_until;

static void queue_ack(int syn) {
    if (drop_ack_every && !syn && ++ack_count % drop_ack_every == 0) return;
    acks[ack_tail].ack = peer_next;
    acks[ack_tail].win = window_shut_until > (int)ticks ? 0 : (uint16_t)peer_window;
    acks[ack_tail].syn = syn;
    ack_tail = (ack_tail + 1) % QUEUE;
}

/* The peer: keeps only the next expected bytes (no reassembly), ACKs all. */
int ip_send(uint32_t dst, uint8_t proto, const void* payload, uint16_t len) {
    (void)dst; (void)proto;
    const uint8_t* t = (const uint8_t*)payload;
    uint32_t seq = net_bswap32(*(const uint32_t*)(t + 4));
    uint8_t off = (uint8_t)((t[12] >> 4) * 4);
    uint32_t n = (uint32_t)(len - off);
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
    if (ack_head == ack_tail) return 0;
    tcp_conn_t* c = &tcp_conns[0];
    uint8_t ip[20 + 24];
    memset(ip, 0, sizeof(ip));
    int syn = acks[ack_head].syn;
    uint16_t tcp_len = syn ? 24 : 20;
    *(uint32_t*)(ip + 12) = net_bswap32(c->remote_ip);
    *(uint32_t*)(ip + 16) = net_bswap32(net_cfg.ip);
    uint8_t* t = ip + 20;
    *(uint16_t*)(t + 0) = net_bswap16(c->remote_port);
    *(uint16_t*)(t + 2) = net_bswap16(c->local_port);
    *(uint32_t*)(t + 4) = net_bswap32(syn ? PEER_ISN : PEER_ISN + 1);
    *(uint32_t*)(t + 8) = net_bswap32(acks[ack_head].ack);
    t[12] = (uint8_t)((tcp_len / 4) << 4);
    t[13] = (uint8_t)(TCP_FLAG_ACK | (syn ? TCP_FLAG_SYN : 0));
    *(uint16_t*)(t + 14) = net_bswap16(acks[ack_head].win);
    if (syn) { t[20] = 2; t[21] = 4; *(uint16_t*)(t + 22) = net_bswap16(1460); }
    *(uint16_t*)(t + 16) = net_l4_csum(c->remote_ip, net_cfg.ip, IP_PROTO_TCP, t, tcp_len);
    ack_head = (ack_head + 1) % QUEUE;
    tcp_input(ip, 20, (uint16_t)(20 + tcp_len));
    return 1;
}

static uint8_t data[TOTAL];

static int transfer(uint32_t len, uint32_t window, int drop, int drop_ack) {
    memset(tcp_conns, 0, sizeof(tcp_conns));
    ack_head = ack_tail = segments = ack_count = max_flight = window_shut_until = 0;
    peer_got = 0; peer_window = window; drop_every = drop; drop_ack_every = drop_ack;
    int h = net_tcp_open(0x0A000002, 80);
    if (h < 0) return -100;
    return net_tcp_write(h, data, len);
}

int main(void) {
    net_status.driver = NET_DRIVER_NE2000;
    net_cfg.configured = 1;
    net_cfg.ip = 0x0A00020F;
    for (int i = 0; i < TOTAL; i++) data[i] = (uint8_t)(i * 31 + (i >> 9));

    CHECK(transfer(TOTAL, 65535, 0, 0) == TOTAL);
    CHECK(peer_got == TOTAL && t_memcmp(received, data, TOTAL) == 0);
    CHECK(max_flight >= 8 * 1460);                        /* really a window, not stop-and-wait */

    CHECK(transfer(TOTAL, 65535, 13, 0) == TOTAL);        /* lost data */
    CHECK(t_memcmp(received, data, TOTAL) == 0);

    CHECK(transfer(TOTAL, 65535, 0, 3) == TOTAL);         /* lost ACKs */
    CHECK(t_memcmp(received, data, TOTAL) == 0);

    CHECK(transfer(20000, 2000, 0, 0) == 20000);          /* window of little over one segment */
    CHECK(max_flight <= 2000 && t_memcmp(received, data, 20000) == 0);

    CHECK(transfer(1, 65535, 0, 0) == 1);
    CHECK(peer_got == 1);

    /* The window closes right after the handshake and opens two seconds later:
     * probes must keep the connection going. */
    memset(tcp_conns, 0, sizeof(tcp_conns));
    ack_head = ack_tail = segments = 0; peer_got = 0; peer_window = 65535; drop_every = drop_ack_every = 0;
    window_shut_until = 0;
    int h = net_tcp_open(0x0A000002, 80);
    tcp_conns[h].snd_wnd = 0;
    window_shut_until = (int)ticks + 800;
    CHECK(net_tcp_write(h, data, 20000) == 20000);
    CHECK(peer_got == 20000 && t_memcmp(received, data, 20000) == 0);

    /* A peer that stops answering: give up, report it. */
    CHECK(transfer(20000, 65535, 1, 0) == -1);

    REPORT("net_tcp");
}
