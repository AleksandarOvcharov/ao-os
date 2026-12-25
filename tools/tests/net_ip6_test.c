/* IPv6 against a simulated network: taking addresses, neighbours, routers, choosing the way, echo, TCP and UDP,
 * and packets that are damaged or forged. */
#include "net_host_test.h"
#include "../../kernel/net/ip6/ip6.c"
#include "../../kernel/net/ip6/addresses.c"
#include "../../kernel/net/ip6/icmp6.c"
#include "../../kernel/net/ip6/router.c"
#define send nd_send
#include "../../kernel/net/ip6/neighbour.c"
#undef send
#include "../../kernel/net/link/neighbour.c"
#include "../../kernel/net/ip/route.c"

net_status_t net_status;
net_config_t net_cfg;
net_config6_t net_cfg6;

int fw_in(int what, net_addr_t from, uint16_t port) { (void)from; (void)port; return !(fw_shut & what); }

static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ++ticks / 4; }
int net_poll(void) { return 0; }
static int in_poll = 1;                      /* so that nothing waits */
int net_in_poll(void) { return in_poll; }
int arp_request(uint32_t ip) { (void)ip; return 0; }
uint32_t ip_next_hop(uint32_t dst) { return dst; }
int ip_send(uint32_t dst, uint8_t proto, const void* p, uint16_t len) { (void)dst; (void)proto; (void)p; (void)len; return 0; }

static uint8_t sent[8][1514];
static uint16_t sent_len[8];
static int count;
int net_send_packet(const uint8_t* data, uint16_t len) {
    if (count < 8) { memcpy(sent[count], data, len); sent_len[count] = len; }
    count++;
    return 0;
}

static int answered, unreachables, tcps, udps;
static net_addr_t tcp_from;
void icmp_answered(net_addr_t from, uint16_t seq) { (void)from; answered = seq; }
void tcp_unreachable(net_addr_t dst, uint16_t port, uint16_t dport, uint32_t seq) {
    unreachables += dst.b[0] == 0x20 && port == 0x1234 && dport == 80 && seq == 7;
}
void tcp_input(net_addr_t src, net_addr_t dst, const uint8_t* t, uint16_t len) { (void)dst; (void)t; (void)len; tcp_from = src; tcps++; }
void udp_input(net_addr_t src, net_addr_t dst, const uint8_t* u, uint16_t len) { (void)src; (void)dst; (void)u; (void)len; udps++; }

static net_addr_t addr(const char* s) { net_addr_t a = {{0}}; CHECK(net_parse_addr(s, &a)); return a; }

static const uint8_t her_mac[6] = {2, 0, 0, 0, 0, 9};

/* A frame from someone else. For ICMPv6 the checksum is filled in. */
static void arrive_with(net_addr_t src, net_addr_t dst, uint8_t next, uint8_t hops, const uint8_t* p, uint16_t len, int cut) {
    static uint8_t f[1600];
    memset(f, 0, sizeof(f));
    memcpy(f + 6, her_mac, 6);
    f[12] = 0x86; f[13] = 0xDD; f[14] = 0x60;
    f[18] = (uint8_t)(len >> 8); f[19] = (uint8_t)len;
    f[20] = next; f[21] = hops;
    memcpy(f + 22, src.b, 16);
    memcpy(f + 38, dst.b, 16);
    memcpy(f + 54, p, len);
    if (next == IP_PROTO_ICMPV6) {
        f[56] = f[57] = 0;
        uint16_t c = net_l4_csum(src, dst, next, f + 54, len);
        memcpy(f + 56, &c, 2);
    }
    ip6_input(f, (uint16_t)(54 + len - cut));
}
static void arrive(net_addr_t src, net_addr_t dst, uint8_t next, uint8_t hops, const uint8_t* p, uint16_t len) {
    arrive_with(src, dst, next, hops, p, len, 0);
}

static void seconds(int n) { while (n--) for (int i = 0; i < TIMER_HZ; i++) ip6_tick(); }

/* The packets sent since count was 0 with this ICMPv6 type; *at is the last one. */
static int sent_icmp(uint8_t type, const uint8_t** at) {
    int n = 0;
    for (int i = 0; i < count && i < 8; i++)
        if (sent[i][20] == IP_PROTO_ICMPV6 && sent[i][54] == type) { n++; if (at) *at = sent[i]; }
    return n;
}

static void put32be(uint8_t* p, uint32_t v) { v = net_bswap32(v); memcpy(p, &v, 4); }

/* A router's announcement: prefix/64 and a DNS server. */
static void announce(const char* router, uint16_t life, const char* prefix, uint8_t flags, uint32_t valid, uint32_t preferred, uint8_t hops) {
    uint8_t m[16 + 8 + 32 + 24] = {134};
    net_addr_t p = addr(prefix), dns = addr("2001:db8::53");
    m[6] = (uint8_t)(life >> 8); m[7] = (uint8_t)life;
    m[16] = 1; m[17] = 1; memcpy(m + 18, her_mac, 6);
    m[24] = 3; m[25] = 4; m[26] = 64; m[27] = flags;
    put32be(m + 28, valid); put32be(m + 32, preferred);
    memcpy(m + 40, p.b, 16);
    m[56] = 25; m[57] = 3; put32be(m + 60, 600);
    memcpy(m + 64, dns.b, 16);
    arrive(addr(router), addr("ff02::1"), IP_PROTO_ICMPV6, hops, m, sizeof(m));
}

static void texts(void) {
    static const char* const same[] = {"::", "::1", "fe80::1", "2001:db8::53", "1:2:3:4:5:6:7:8", "1::8", "1:0:3:4:5:6:7:8", "1:0:0:4::8", "ff02::1:ff00:1", "1:2:3:4:5:6:7:0", "10.0.2.2"};
    static const char* const bad[] = {"", ":", ":::", "1::2::3", "1:2:3:4:5:6:7", "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7:8::", "12345::", "g::", "fe80::1%eth0", "1:", ":1", "[::1", "[]", "[", "::1.2.3", "1:2:3:4:5:6:7:1.2.3.4", "example.com", "::1 "};
    char text[NET_ADDR_TEXT];
    net_addr_t a;
    for (unsigned i = 0; i < sizeof(same) / sizeof(*same); i++) {
        CHECK(net_parse_addr(same[i], &a));
        net_addr_text(a, text);
        CHECK(strcmp(text, same[i]) == 0);
    }
    for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); i++) { if (net_parse_addr(bad[i], &a)) printf("taken: '%s'\n", bad[i]); CHECK(!net_parse_addr(bad[i], &a)); }
    net_addr_text(addr("2001:0DB8:0:0:1:0:0:1"), text);
    CHECK(strcmp(text, "2001:db8::1:0:0:1") == 0);
    CHECK(net_to_v4(addr("::ffff:1.2.3.4")) == 0x01020304 && net_to_v4(addr("::1")) == 0);
    CHECK(net_addr_eq(addr("[fe80::1]"), addr("fe80:0:0::1")));
    net_addr_text(addr("1111:2222:3333:4444:5555:6666:7777:8888"), text);
    CHECK(strlen(text) == 39);
}

int main(void) {
    const uint8_t* f;
    net_addr_t src;
    net_status.driver = NET_DRIVER_NE2000;
    memcpy(net_status.mac, "\x52\x54\0\x12\x34\x56", 6);
    texts();

    /* The first address: asked for, and ours after a second of silence. */
    seconds(1);
    CHECK(count == 0);                                              /* not started */
    ip6_start();
    CHECK(ip6_link_local(net_cfg6.addr[0].ip) && !ip6_ours(net_cfg6.addr[0].ip));
    seconds(1);
    CHECK(count == 2 && sent[0][20] == 0 && sent[0][62] == 143);   /* the groups, then the question */
    CHECK(sent_icmp(135, &f) == 1 && sent_len[1] == 78);
    memcpy(src.b, f + 22, 16);
    CHECK(net_addr_none(src) && f[0] == 0x33 && f[1] == 0x33 && f[2] == 0xFF && f[21] == 255);
    CHECK(net_cfg6.addr[0].state == NET6_TRYING);

    /* Somebody has it: another is taken. */
    net_addr_t first = net_cfg6.addr[0].ip;
    uint8_t na[32] = {136, 0, 0, 0, 0x20, [24] = 2, [25] = 1};
    memcpy(na + 8, first.b, 16);
    memcpy(na + 26, her_mac, 6);
    arrive(first, addr("ff02::1"), IP_PROTO_ICMPV6, 64, na, 32);    /* passed on by a router: forged */
    CHECK(net_addr_eq(net_cfg6.addr[0].ip, first));
    arrive(first, addr("ff02::1"), IP_PROTO_ICMPV6, 255, na, 32);
    CHECK(!net_addr_eq(net_cfg6.addr[0].ip, first) && net_cfg6.addr[0].state == NET6_TRYING);
    /* Somebody wants the same one. */
    first = net_cfg6.addr[0].ip;
    uint8_t ns[32] = {135};
    memcpy(ns + 8, first.b, 16);
    arrive((net_addr_t){{0}}, ip6_group_of(first), IP_PROTO_ICMPV6, 255, ns, 24);
    CHECK(!net_addr_eq(net_cfg6.addr[0].ip, first));

    count = 0;
    seconds(2);
    net_addr_t me = net_cfg6.addr[0].ip, her = addr("fe80::9");
    CHECK(net_cfg6.addr[0].state == NET6_READY && ip6_ours(me) && sent_icmp(133, 0) == 1);
    seconds(20);
    CHECK(sent_icmp(133, 0) == 3);                                   /* gives up asking for a router */
    CHECK(!ip6_source(addr("2001:db8::1"), &src) && ip6_source(her, &src) && net_addr_eq(src, me));

    /* A neighbour asks for us, and is known from then on. */
    count = 0;
    memcpy(ns + 8, me.b, 16);
    ns[24] = 1; ns[25] = 1;
    memcpy(ns + 26, her_mac, 6);
    arrive(her, ip6_group_of(me), IP_PROTO_ICMPV6, 255, ns, 32);
    CHECK(count == 1 && sent_icmp(136, &f) == 1 && f[58] == 0x60 && memcmp(f, her_mac, 6) == 0);
    CHECK(memcmp(f + 62, me.b, 16) == 0 && memcmp(f + 80, net_status.mac, 6) == 0);
    CHECK(net_l4_csum(me, her, IP_PROTO_ICMPV6, f + 54, 32) == 0);
    count = 0;                                                      /* another computer checks our address */
    arrive((net_addr_t){{0}}, ip6_group_of(me), IP_PROTO_ICMPV6, 255, ns, 24);
    CHECK(count == 1 && f[58] == 0x20 && f[0] == 0x33);
    ns[25] = 0;                                                     /* an option without length */
    arrive(her, ip6_group_of(me), IP_PROTO_ICMPV6, 255, ns, 32);

    /* One we do not know is asked for. */
    count = 0;
    uint8_t mac[6];
    CHECK(neigh_resolve(addr("fe80::7"), mac) == -2 && sent_icmp(135, &f) == 1 && f[78] == 1);
    net_addr_t seven = addr("fe80::7");
    memcpy(na + 8, seven.b, 16);
    arrive(seven, me, IP_PROTO_ICMPV6, 255, na, 32);
    CHECK(neigh_resolve(seven, mac) == 0 && memcmp(mac, her_mac, 6) == 0);

    /* A router: an address in its prefix, a way out, a DNS server. */
    announce("fe80::9", 1800, "2001:db8:1:2::", 0xC0, 9000, 5000, 64);
    CHECK(!net_cfg6.router_left);                                   /* came from outside */
    announce("2001:db8::9", 1800, "2001:db8:1:2::", 0xC0, 9000, 5000, 255);
    CHECK(!net_cfg6.router_left);                                   /* not from a link-local address */
    announce("fe80::9", 1800, "2001:db8:1:2::", 0xC0, 9000, 5000, 255);
    CHECK(net_cfg6.router_left == 1800 && net_addr_eq(net_cfg6.router, her) && net_cfg6.dns_left == 600);
    CHECK(net_cfg6.addr[1].state == NET6_TRYING && memcmp(net_cfg6.addr[1].ip.b, addr("2001:db8:1:2::").b, 8) == 0);
    CHECK(!ip6_source(addr("2001:db8::1"), &src));
    seconds(2);
    net_addr_t out = net_cfg6.addr[1].ip;
    CHECK(ip6_source(addr("2a00::1"), &src) && net_addr_eq(src, out));
    CHECK(net_addr_eq(ip6_next_hop(addr("2a00::1")), her) && net_addr_eq(ip6_next_hop(addr("2001:db8:1:2::7")), addr("2001:db8:1:2::7")));

    /* The most fitting source; a second prefix whose neighbours are behind the router; what is no /64 for us. */
    announce("fe80::9", 1800, "fd00:1::", 0x40, NET6_FOREVER, NET6_FOREVER, 255);
    announce("fe80::9", 1800, "2001:db8:5::", 0x80, 9000, 5000, 255);
    announce("fe80::9", 1800, "fe80::", 0xC0, 9000, 5000, 255);
    seconds(2);
    CHECK(net_cfg6.addr[2].state == NET6_READY && !net_cfg6.addr[3].state);
    CHECK(ip6_source(addr("fd00:1::5"), &src) && src.b[0] == 0xFD && net_addr_eq(ip6_next_hop(addr("fd00:1::5")), her));
    CHECK(ip6_source(addr("2a00::1"), &src) && net_addr_eq(src, out));

    /* Times: a forged short one leaves two hours; they run out. */
    announce("fe80::9", 1800, "2001:db8:1:2::", 0xC0, 0, 0, 255);
    CHECK(net_cfg6.addr[1].valid == 7200 && !net_cfg6.addr[1].preferred);
    CHECK(ip6_source(addr("2a00::1"), &src) && src.b[0] == 0xFD);   /* now the other is better */
    announce("fe80::9", 10, "2001:db8:1:2::", 0xC0, 8000, 8000, 255);
    CHECK(net_cfg6.addr[1].valid == 8000 && net_addr_eq(net_cfg6.addr[1].ip, out));
    seconds(11);
    CHECK(!net_cfg6.router_left && !ip6_source(addr("2a00::1"), &src));
    seconds(8000);
    CHECK(!net_cfg6.addr[1].state && net_cfg6.addr[2].state == NET6_READY && net_cfg6.addr[2].valid == NET6_FOREVER);

    /* Echo, both ways, and to everyone. */
    neigh_learn(her, her_mac);
    uint8_t ping[12] = {128, 0, 0, 0, 0, 1, 0, 5, 'p', 'i', 'n', 'g'};
    count = 0;
    arrive(her, me, IP_PROTO_ICMPV6, 64, ping, 12);
    CHECK(sent_icmp(129, &f) == 1 && memcmp(f + 58, ping + 4, 8) == 0 && net_l4_csum(me, her, IP_PROTO_ICMPV6, f + 54, 12) == 0);
    arrive(her, addr("ff02::1"), IP_PROTO_ICMPV6, 64, ping, 12);
    CHECK(sent_icmp(129, &f) == 2 && memcmp(f + 22, me.b, 16) == 0);
    ticks += 4 * (TTL_TICKS + 1);                               /* her address is old: it is used, and asked for again */
    count = 0;
    arrive(her, me, IP_PROTO_ICMPV6, 64, ping, 12);
    CHECK(sent_icmp(129, &f) == 1 && memcmp(f, her_mac, 6) == 0 && sent_icmp(135, &f) == 1);
    neigh_learn(her, her_mac);
    count = 0;
    fw_shut = FW_PING;
    arrive(her, me, IP_PROTO_ICMPV6, 64, ping, 12);
    CHECK(sent_icmp(129, &f) == 0);
    fw_shut = 0;
    ping[0] = 129;
    arrive(her, me, IP_PROTO_ICMPV6, 64, ping, 12);
    CHECK(answered == 5);

    /* "Unreachable" finds the connection it is about. */
    uint8_t err[8 + 40 + 8] = {1, [8] = 0x60, [14] = 6, [32] = 0x20, [48] = 0x12, 0x34, 0, 80, 0, 0, 0, 7};
    arrive(her, me, IP_PROTO_ICMPV6, 64, err, sizeof(err));
    arrive(her, me, IP_PROTO_ICMPV6, 64, err, sizeof(err) - 1);
    CHECK(unreachables == 1);

    /* TCP and UDP, also behind options; fragments, damaged and forged packets are dropped. */
    uint8_t p[64] = {0};
    arrive(her, me, 6, 64, p, 20);
    arrive(her, me, 17, 64, p, 8);
    CHECK(tcps == 1 && udps == 1 && net_addr_eq(tcp_from, her));
    p[0] = 60; p[8] = 6;                                             /* hop options, end options, TCP */
    arrive(her, me, 0, 64, p, 36);
    CHECK(tcps == 2);
    p[9] = 200;                                                     /* longer than the packet */
    arrive(her, me, 0, 64, p, 36);
    arrive(her, me, 0, 64, p, 4);
    p[0] = 6;
    arrive(her, me, 44, 64, p, 36);                                 /* a fragment */
    p[3] = 1;
    arrive(her, me, 43, 64, p, 36);                                 /* a route that goes on */
    arrive_with(her, me, 6, 64, p, 20, 1);                          /* cut off */
    arrive(addr("10.0.2.3"), me, 6, 64, p, 20);                     /* an IPv4 sender */
    arrive(addr("ff02::1"), me, 6, 64, p, 20);
    arrive(her, addr("fe80::1234"), 6, 64, p, 20);                  /* not for us */
    arrive(her, addr("ff02::1"), 6, 64, p, 20);
    CHECK(tcps == 2 && udps == 1);
    CHECK(ip6_send(me, her, 17, sent, IP6_MOST + 1) == -1);

    /* Noise in every kind of message: nothing may read past the end. */
    static const uint8_t kinds[] = {1, 128, 129, 130, 134, 135, 136};
    for (int i = 0; i < 20000; i++) {
        uint16_t len = (uint16_t)(net_rand32() % 100);
        uint8_t* noise = malloc(len ? len : 1);
        random_bytes(noise, len);
        if (len > 1) { noise[0] = kinds[net_rand32() % sizeof(kinds)]; noise[1] = 0; }
        uint8_t* frame = malloc(54u + len);
        memset(frame, 0, 54);
        frame[14] = 0x60; frame[19] = (uint8_t)len; frame[20] = 58; frame[21] = 255;
        memcpy(frame + 22, her.b, 16);
        memcpy(frame + 38, addr("ff02::1").b, 16);
        memcpy(frame + 54, noise, len);
        if (len >= 8) {
            frame[56] = frame[57] = 0;
            uint16_t c = net_l4_csum(her, addr("ff02::1"), 58, frame + 54, len);
            memcpy(frame + 56, &c, 2);
        }
        ip6_input(frame, (uint16_t)(54 + len));
        free(frame);
        free(noise);
    }
    CHECK(ip6_link_local(net_cfg6.addr[0].ip));

    /* Off: nothing is sent, answered or learnt from a router. And on again: a new address, and a router is asked for. */
    ip6_stop();
    count = 0;
    announce("fe80::9", 1800, "2001:db8:1::", 0xC0, 7200, 7200, 255);
    seconds(20);
    CHECK(count == 0 && !net_cfg6.addr[0].state && !net_cfg6.addr[1].state && !net_cfg6.router_left);
    CHECK(!ip6_source(addr("fe80::9"), &src));
    ip6_start();
    seconds(3);
    CHECK(net_cfg6.addr[0].state == NET6_READY && sent_icmp(133, &f) == 1);

    REPORT("net_ip6");
}
