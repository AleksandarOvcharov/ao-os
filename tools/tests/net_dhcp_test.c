/* DHCP lease upkeep: dhcp.c is #included and driven second by second against
 * a fake UDP layer, so lease times of hours can be checked instantly. */
#include "net_host_test.h"
#include "../../kernel/net/dhcp/message.c"
#include "../../kernel/net/dhcp/client.c"
#include "../../kernel/net/dhcp/lease.c"

net_status_t net_status;
net_config_t net_cfg;

static uint32_t ticks;
static int bound, unicasts, broadcasts, announces, arp_known = 1;
static uint8_t sent[300], reply[300];
static int reply_len;

uint32_t timer_get_ticks(void) { return ticks; }
void klog_warn(const char* m) { (void)m; }
int udp_bind(uint16_t port) { (void)port; if (bound) return -1; bound = 1; return 0; }
void udp_unbind(int s) { (void)s; bound = 0; }
int udp_recv(int s, void* buf, uint16_t max, net_addr_t* ip, uint16_t* port, uint32_t t) {
    (void)s; (void)max; (void)ip; (void)port; (void)t;
    ticks++;
    int n = reply_len;
    if (n) memcpy(buf, reply, (size_t)n);
    reply_len = 0;
    return n;
}
int udp_send_from(uint16_t sp, net_addr_t dst, uint16_t dp, const void* d, uint16_t len) {
    (void)sp; (void)dst; (void)dp; memcpy(sent, d, len); unicasts++; return 0;
}
int udp_send_broadcast(uint16_t sp, uint16_t dp, const void* d, uint16_t len) {
    (void)sp; (void)dp; memcpy(sent, d, len); broadcasts++; return 0;
}
void arp_send_announce(void) { announces++; }
int neigh_cached_or_request(net_addr_t ip) { (void)ip; return arp_known; }
net_addr_t net_next_hop(net_addr_t dst) { return dst; }

static uint8_t* opt32(uint8_t* p, uint8_t code, uint32_t v) {
    v = net_bswap32(v);
    return put_opt(p, code, 4, &v);
}

/* Queues a server reply to the last request sent. */
static void answer(uint8_t type, uint32_t ip, uint32_t lease) {
    memset(reply, 0, sizeof(reply));
    reply[0] = 2;
    memcpy(reply + 4, sent + 4, 4);
    memcpy(reply + 28, sent + 28, 6);
    *(uint32_t*)(reply + 16) = net_bswap32(ip);
    *(uint32_t*)(reply + 236) = net_bswap32(DHCP_MAGIC);
    uint8_t* p = put_opt(reply + 240, 53, 1, &type);
    p = opt32(p, 54, 0x0A000202);
    if (lease) p = opt32(p, 51, lease);
    *p = 255;
    reply_len = 300;
}

static void seconds(int n) {
    for (int i = 0; i < n * TIMER_HZ; i++) dhcp_tick();
}

static void start(uint32_t lease) {
    dhcp_reply_t ack;
    memset(&ack, 0, sizeof(ack));
    ack.yiaddr = 0x0A00020F;
    ack.lease = lease;
    memset(&net_cfg, 0, sizeof(net_cfg));
    ls.state = L_NONE;
    close_sock();
    unicasts = broadcasts = announces = 0;
    arp_known = 1;
    apply_ack(&ack, 0x0A000202);
}

int main(void) {
    net_status.driver = NET_DRIVER_NE2000;

    /* T1 = 50 s: a unicast REQUEST naming our address, no options 50/54. */
    start(100);
    CHECK(net_cfg.configured && net_cfg.lease_left == 100 && announces == 1);
    seconds(49);
    CHECK(unicasts == 0 && broadcasts == 0 && !bound);
    seconds(1);
    CHECK(unicasts == 1 && ls.state == L_RENEWING && bound);
    CHECK(net_bswap32(*(uint32_t*)(sent + 12)) == 0x0A00020F);
    CHECK(sent[10] == 0 && sent[11] == 0);
    for (int i = 240; i < 300 && sent[i] != 255; i += 2 + sent[i + 1])
        CHECK(sent[i] != 50 && sent[i] != 54);

    /* The ACK restarts the clock and releases the port. */
    answer(DHCP_ACK, 0x0A00020F, 100);
    dhcp_tick();
    CHECK(ls.state == L_BOUND && net_cfg.lease_left == 100 && !bound);
    CHECK(announces == 1);

    /* No answer: rebinding by broadcast at T2, then the address is dropped
     * and DISCOVER -> OFFER -> REQUEST -> ACK gets a new one. */
    start(100);
    seconds(87);
    CHECK(ls.state == L_RENEWING && unicasts > 1 && broadcasts == 0);
    seconds(1);
    CHECK(ls.state == L_REBINDING && broadcasts == 1 && net_cfg.configured);
    seconds(12);
    CHECK(!net_cfg.configured && net_cfg.ip == 0 && ls.state == L_SELECTING);
    int before = broadcasts;
    seconds(1);
    CHECK(broadcasts == before + 1 && sent[242] == DHCP_DISCOVER);
    seconds(DISCOVER_S);
    CHECK(broadcasts == before + 2);
    answer(DHCP_OFFER, 0x0A000210, 100);
    dhcp_tick();
    CHECK(ls.state == L_REQUESTING && sent[242] == DHCP_REQUEST);
    answer(DHCP_ACK, 0x0A000210, 100);
    dhcp_tick();
    CHECK(ls.state == L_BOUND && net_cfg.configured && net_cfg.ip == 0x0A000210);

    /* A NAK while renewing drops the address at once. */
    start(100);
    seconds(50);
    answer(DHCP_NAK, 0, 0);
    dhcp_tick();
    CHECK(!net_cfg.configured && ls.state == L_SELECTING);

    /* A reply with the wrong transaction id is ignored. */
    start(100);
    seconds(50);
    answer(DHCP_ACK, 0x0A00020F, 100);
    reply[7] ^= 0x55;
    dhcp_tick();
    CHECK(ls.state == L_RENEWING);

    /* Unknown next hop: nothing is sent, and it is retried a second later. */
    start(100);
    arp_known = 0;
    seconds(50);
    CHECK(unicasts == 0);
    arp_known = 1;
    seconds(1);
    CHECK(unicasts == 1);

    /* No lease time, or an infinite one: never renewed. */
    start(0);
    seconds(1000);
    CHECK(ls.state == L_BOUND && unicasts == 0 && net_cfg.lease_left == LEASE_INFINITE);

    /* A fixed address instead: it is not renewed, and not taken away when the lease would have ended. */
    start(100);
    seconds(50);
    dhcp_stop();
    unicasts = broadcasts = 0;
    seconds(200);
    CHECK(net_cfg.configured && !bound && unicasts == 0 && broadcasts == 0);

    REPORT("net_dhcp");
}
