/* Host unit tests: DNS name encoding and response parsing. */
#define NET_HOST_TEST 1
#include "net_host_test.h"
#include "../../kernel/net/dns/message.c"
#include "../../kernel/net/dns/resolve.c"

net_status_t net_status;
net_config_t net_cfg;
net_config6_t net_cfg6;
static int global;
int ip6_source(net_addr_t dst, net_addr_t* src) { (void)dst; *src = (net_addr_t){{global ? 0x20 : 0xFD}}; return 1; }
uint32_t timer_get_ticks(void) { static uint32_t t; return t += 3; }
int udp_bind(uint16_t p) { (void)p; return 0; }
void udp_unbind(int s) { (void)s; }
void udp_set_owner(int s, uint64_t o) { (void)s; (void)o; }

static int put(uint8_t* b, int n, const void* d, int l) { memcpy(b + n, d, l); return n + l; }
static int u16(uint8_t* b, int n, uint16_t v) { b[n] = v >> 8; b[n+1] = v & 0xFF; return n + 2; }
static int u32(uint8_t* b, int n, uint32_t v) { u16(b, n, v >> 16); u16(b, n + 2, v & 0xFFFF); return n + 4; }

/* Header + question "a.bc" A IN, as a real server echoes it. */
static int header(uint8_t* b, uint16_t id, uint16_t flags, uint16_t an) {
    int n = 0;
    n = u16(b, n, id); n = u16(b, n, flags); n = u16(b, n, 1); n = u16(b, n, an);
    n = u16(b, n, 0); n = u16(b, n, 0);
    n = put(b, n, "\1a\2bc\0", 6);
    n = u16(b, n, 1); n = u16(b, n, 1);
    return n;
}

/* A server that knows both addresses, or drops one kind of question. */
static uint8_t asked[2][300];
static int waiting, queries, has_v4, has_v6, silent;
static net_addr_t to;
int udp_send_from(uint16_t s, net_addr_t d, uint16_t p, const void* b, uint16_t l) {
    (void)s; (void)p;
    queries++;
    to = d;
    uint16_t type = net_read16((const uint8_t*)b + l - 4);
    if (type != silent) memcpy(asked[waiting++], b, l);
    return 0;
}
int udp_recv(int s, void* out, uint16_t m, net_addr_t* a, uint16_t* p, uint32_t t) {
    (void)s; (void)m; (void)t;
    if (!waiting) return 0;
    uint8_t* q = asked[--waiting];
    uint8_t* b = out;
    int n = 12 + skip_name(q + 12, 288, 0) + 4;
    uint16_t type = net_read16(q + n - 4);
    int known = type == 1 ? has_v4 : has_v6;
    memcpy(b, q, (size_t)n);
    u16(b, 2, 0x8180); u16(b, 6, (uint16_t)known);
    if (known) {
        n = put(b, n, "\xC0\x0C", 2); n = u16(b, n, type); n = u16(b, n, 1); n = u32(b, n, 60);
        n = u16(b, n, type == 1 ? 4 : 16);
        n = put(b, n, type == 1 ? "\1\2\3\4" : "\x20\1\0\0\0\0\0\0\0\0\0\0\0\0\0\7", type == 1 ? 4 : 16);
    }
    *a = to; *p = 53;
    return n;
}

static net_addr_t fixed;
int net_dns_fixed(net_addr_t* out) { *out = fixed; return !net_addr_none(fixed); }

static void both_kinds(void) {
    net_host_t h;
    net_status.driver = NET_DRIVER_NE2000;
    net_cfg = (net_config_t){ .dns = 0x0A000203, .dhcp = 1, .configured = 1 };
    has_v4 = has_v6 = 1;
    CHECK(net_dns_resolve("a.one", &h) == 1 && h.n == 1 && net_to_v4(h.a[0]) == 0x01020304 && queries == 1);     /* no IPv6 here */
    net_cfg6.addr[1].state = NET6_READY;
    CHECK(net_dns_resolve("a.two", &h) == 1 && h.n == 2 && net_to_v4(h.a[0]) == 0x01020304 && h.a[1].b[15] == 7);   /* a private address */
    global = 1;
    CHECK(net_dns_resolve("a.three", &h) == 1 && h.n == 2 && h.a[0].b[0] == 0x20 && net_to_v4(h.a[1]) == 0x01020304);
    queries = 0;
    CHECK(net_dns_resolve("A.Three", &h) == 1 && h.n == 2 && queries == 0);                                       /* remembered */
    has_v4 = 0;
    CHECK(net_dns_resolve("a.four", &h) == 1 && h.n == 1 && h.a[0].b[0] == 0x20);
    has_v6 = 0;
    CHECK(net_dns_resolve("a.five", &h) == 0);
    has_v4 = has_v6 = 1;
    silent = 28;
    CHECK(net_dns_resolve("a.six", &h) == 1 && h.n == 1 && net_to_v4(h.a[0]) == 0x01020304);
    silent = 0;
    CHECK(net_dns_resolve("[fe80::1]", &h) == 1 && h.n == 1 && h.a[0].b[0] == 0xFE);
    /* A server that a router names, if DHCP named none. */
    net_cfg6.dns = (net_addr_t){{0x20, [15] = 0x53}};
    net_cfg6.dns_left = 60;
    CHECK(net_dns_resolve("a.seven", &h) == 1 && net_to_v4(to) == 0x0A000203);
    net_cfg.guessed = 1;
    CHECK(net_dns_resolve("a.eight", &h) == 1 && to.b[15] == 0x53);
    net_cfg = (net_config_t){ .configured = 1 };                 /* a fixed address, and no server set */
    CHECK(net_dns_resolve("a.nine", &h) == 1 && to.b[15] == 0x53);
    fixed = net_v4(0x01010101);                                 /* the user's goes before all others */
    CHECK(net_dns_resolve("a.ten", &h) == 1 && net_to_v4(to) == 0x01010101);
    queries = 0;
    CHECK(net_dns_resolve("a.ten", &h) == 1 && queries == 0);
    net_dns_forget();
    CHECK(net_dns_resolve("a.ten", &h) == 1 && queries > 0);
    fixed = (net_addr_t){{0}};
    net_cfg6.dns_left = 0;
    CHECK(net_dns_resolve("a.eleven", &h) == 0);
}

int main(void) {
    both_kinds();
    uint8_t out[64];
    CHECK(encode_name("a.bc", out, sizeof(out)) == 6);
    CHECK(t_memcmp(out, "\1a\2bc\0", 6) == 0);
    CHECK(encode_name("EXAMPLE.Com", out, sizeof(out)) == 13);   /* lower-cased */
    CHECK(out[1] == 'e');
    CHECK(encode_name("a..b", out, sizeof(out)) == -1);          /* empty label */
    CHECK(encode_name("", out, sizeof(out)) == -1);
    CHECK(encode_name("a.b", out, 3) == -1);                     /* too small */
    char longlabel[80]; memset(longlabel, 'x', 70); longlabel[70] = 0;
    CHECK(encode_name(longlabel, out, sizeof(out)) == -1);       /* label > 63 */

    uint8_t r[512]; net_addr_t ip = {{0}}; uint32_t ttl = 0; int n;

    /* Plain A answer using a compression pointer to the question name. */
    n = header(r, 0xBEEF, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 60);
    n = u16(r, n, 4); n = put(r, n, "\x5D\xB8\xD8\x22", 4);
    CHECK(parse_response(r, n, 0xBEEF, DNS_A, &ip, &ttl) == 1);
    CHECK(net_to_v4(ip) == 0x5DB8D822u && ttl == 60);
    CHECK(parse_response(r, n, 0xBEE0, DNS_A, &ip, &ttl) == -1);        /* wrong transaction id */

    /* CNAME first, then the A record. */
    n = header(r, 7, 0x8180, 2);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 5); n = u16(r, n, 1); n = u32(r, n, 30);
    n = u16(r, n, 5); n = put(r, n, "\3www\xC0\x0C", 6 > 5 ? 5 : 5);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 99999);
    n = u16(r, n, 4); n = put(r, n, "\x01\x02\x03\x04", 4);
    ip = (net_addr_t){{0}};
    CHECK(parse_response(r, n, 7, DNS_A, &ip, &ttl) == 1 && net_to_v4(ip) == 0x01020304u);

    /* NXDOMAIN, and a query echoed back (QR bit clear). */
    n = header(r, 9, 0x8183, 0);
    CHECK(parse_response(r, n, 9, DNS_A, &ip, &ttl) == 0);
    n = header(r, 9, 0x0100, 0);
    CHECK(parse_response(r, n, 9, DNS_A, &ip, &ttl) == -1);

    /* Truncations at every length must be rejected without reading past the end. */
    n = header(r, 3, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 5);
    n = u16(r, n, 4); n = put(r, n, "\x09\x09\x09\x09", 4);
    for (int cut = 0; cut < n; cut++) {
        uint8_t copy[512]; memcpy(copy, r, cut);
        int rc = parse_response(copy, cut, 3, DNS_A, &ip, &ttl);
        CHECK(rc != 1);
    }
    /* Pointer loop / oversized rdlength must not hang or overflow. */
    n = header(r, 4, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 5);
    n = u16(r, n, 0xFFFF);
    CHECK(parse_response(r, n, 4, DNS_A, &ip, &ttl) == -1);

    REPORT("net_dns");
}
