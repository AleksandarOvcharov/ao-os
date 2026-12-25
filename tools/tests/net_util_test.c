/* Host unit tests: checksums, IPv4 parsing, PRNG sanity. */
#define NET_HOST_TEST 1
#include "net_host_test.h"
#include "net_internal.h"

net_status_t net_status;
net_config_t net_cfg;
uint32_t timer_get_ticks(void) { static uint32_t t; return t += 3; }

int main(void) {
    /* Well-known IPv4 header example: checksum must come out as 0xB861. */
    uint8_t h[20] = {0x45,0x00,0x00,0x73,0x00,0x00,0x40,0x00,0x40,0x11,0x00,0x00,
                     0xc0,0xa8,0x00,0x01,0xc0,0xa8,0x00,0xc7};
    uint16_t c = net_csum(h, 20);
    memcpy(h + 10, &c, 2);
    CHECK(h[10] == 0xB8 && h[11] == 0x61);       /* stored in network byte order */
    CHECK(net_csum(h, 20) == 0);                  /* verifies to zero */
    /* The pseudo-header of IPv4, added up the way RFC 793 says, gives what the shared one gives. */
    uint8_t pseudo[12 + 4] = {10,0,2,15, 1,2,3,4, 0,17, 0,4, 'a','b','c','d'};
    CHECK(net_csum(pseudo, 16) == net_l4_csum(net_v4(0x0A00020F), net_v4(0x01020304), 17, "abcd", 4));
    h[3] ^= 1;
    CHECK(net_csum(h, 20) != 0);                  /* corruption detected */

    /* Odd length is padded with a zero byte. */
    uint8_t odd[3] = {0x01, 0x02, 0x03};
    uint8_t even[4] = {0x01, 0x02, 0x03, 0x00};
    CHECK(net_csum(odd, 3) == net_csum(even, 4));

    /* TCP/UDP pseudo-header checksum verifies to zero once stored. */
    uint8_t seg[22] = {0x12,0x34,0x00,0x50,0,0,0,1,0,0,0,0,0x50,0x02,0x20,0x00,0,0,0,0,'h','i'};
    uint16_t sc = net_l4_csum(net_v4(0x0A00020F), net_v4(0x01020304), IP_PROTO_TCP, seg, sizeof(seg));
    memcpy(seg + 16, &sc, 2);
    CHECK(net_l4_csum(net_v4(0x0A00020F), net_v4(0x01020304), IP_PROTO_TCP, seg, sizeof(seg)) == 0);

    CHECK(net_parse_ipv4("1.2.3.4") == 0x01020304u);
    CHECK(net_parse_ipv4("255.255.255.255") == 0xFFFFFFFFu);
    CHECK(net_parse_ipv4("256.1.1.1") == 0);
    CHECK(net_parse_ipv4("1.2.3") == 0);
    CHECK(net_parse_ipv4("1.2.3.4.5") == 0);
    CHECK(net_parse_ipv4("1.2.3.4abc") == 0);
    CHECK(net_parse_ipv4("example.com") == 0);
    CHECK(net_parse_ipv4("") == 0);
    CHECK(net_parse_ipv4("1..2.3") == 0);

    /* The PRNG must not be stuck. */
    uint32_t a = net_rand32(), b = net_rand32(), d = net_rand32();
    CHECK(a != b || b != d);

    char buf[32]; uint32_t pos = 0;
    net_append_ip(buf, &pos, sizeof(buf), 0x0A000202);
    buf[pos] = 0;
    CHECK(strcmp(buf, "10.0.2.2") == 0);
    pos = 0; net_append_u32(buf, &pos, 4, 123456);   /* must not overflow a tiny buffer */
    CHECK(pos < 4);

    REPORT("net_util");
}
