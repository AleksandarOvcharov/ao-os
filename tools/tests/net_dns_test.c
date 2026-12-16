/* Host unit tests: DNS name encoding and response parsing. */
#define NET_HOST_TEST 1
#include "net_host_test.h"
#include "../../kernel/net/dns/dns.c"

net_status_t net_status;
net_config_t net_cfg;
uint32_t timer_get_ticks(void) { static uint32_t t; return t += 3; }
int udp_bind(uint16_t p) { (void)p; return -1; }
void udp_unbind(int s) { (void)s; }
void udp_set_owner(int s, uint64_t o) { (void)s; (void)o; }
int udp_recv(int s, void* b, uint16_t m, uint32_t* a, uint16_t* p, uint32_t t) { (void)s;(void)b;(void)m;(void)a;(void)p;(void)t; return 0; }
int udp_send_from(uint16_t s, uint32_t d, uint16_t p, const void* b, uint16_t l) { (void)s;(void)d;(void)p;(void)b;(void)l; return 0; }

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

int main(void) {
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

    uint8_t r[512]; uint32_t ip = 0, ttl = 0; int n;

    /* Plain A answer using a compression pointer to the question name. */
    n = header(r, 0xBEEF, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 60);
    n = u16(r, n, 4); n = put(r, n, "\x5D\xB8\xD8\x22", 4);
    CHECK(parse_response(r, n, 0xBEEF, &ip, &ttl) == 1);
    CHECK(ip == 0x5DB8D822u && ttl == 60);
    CHECK(parse_response(r, n, 0xBEE0, &ip, &ttl) == -1);        /* wrong transaction id */

    /* CNAME first, then the A record. */
    n = header(r, 7, 0x8180, 2);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 5); n = u16(r, n, 1); n = u32(r, n, 30);
    n = u16(r, n, 5); n = put(r, n, "\3www\xC0\x0C", 6 > 5 ? 5 : 5);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 99999);
    n = u16(r, n, 4); n = put(r, n, "\x01\x02\x03\x04", 4);
    ip = 0;
    CHECK(parse_response(r, n, 7, &ip, &ttl) == 1 && ip == 0x01020304u);

    /* NXDOMAIN, and a query echoed back (QR bit clear). */
    n = header(r, 9, 0x8183, 0);
    CHECK(parse_response(r, n, 9, &ip, &ttl) == 0);
    n = header(r, 9, 0x0100, 0);
    CHECK(parse_response(r, n, 9, &ip, &ttl) == -1);

    /* Truncations at every length must be rejected without reading past the end. */
    n = header(r, 3, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 5);
    n = u16(r, n, 4); n = put(r, n, "\x09\x09\x09\x09", 4);
    for (int cut = 0; cut < n; cut++) {
        uint8_t copy[512]; memcpy(copy, r, cut);
        int rc = parse_response(copy, cut, 3, &ip, &ttl);
        CHECK(rc != 1);
    }
    /* Pointer loop / oversized rdlength must not hang or overflow. */
    n = header(r, 4, 0x8180, 1);
    n = put(r, n, "\xC0\x0C", 2); n = u16(r, n, 1); n = u16(r, n, 1); n = u32(r, n, 5);
    n = u16(r, n, 0xFFFF);
    CHECK(parse_response(r, n, 4, &ip, &ttl) == -1);

    REPORT("net_dns");
}
