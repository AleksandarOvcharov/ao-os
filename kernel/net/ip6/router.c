/* Routers: asking for one, and taking over what it announces (RFC 4861, 4862 and 8106). */
#include "ip6_internal.h"

enum { ROUTER_MAC = 1, PREFIX = 3, DNS_SERVER = 25 };

static int solicits, wait;

void router_advertised(net_addr_t src, const uint8_t* msg, uint16_t len) {
    if (len < 16 || !ip6_link_local(src)) return;
    uint16_t left = net_read16(msg + 6);
    const uint8_t* o = nd_option(msg, len, 16, ROUTER_MAC, 8);
    if (o) neigh_learn(src, o + 2);

    /* shortcut: one router at a time; keep a list if a second one has to take over at once. */
    if (net_addr_eq(src, net_cfg6.router) || !net_cfg6.router_left) {
        net_cfg6.router = src;
        net_cfg6.router_left = left;
    }

    for (uint16_t at = 16; (o = nd_option(msg, len, at, PREFIX, 32)); at = (uint16_t)(o - msg + o[1] * 8)) {
        net_addr_t prefix;
        memcpy(prefix.b, o + 16, 16);
        uint32_t valid = net_read32(o + 4), preferred = net_read32(o + 8);
        if (o[2] != 64 || !(o[3] & 0x40) || preferred > valid) continue;         /* not for making addresses */
        if (ip6_link_local(prefix) || ip6_multicast(prefix)) continue;
        ip6_prefix(prefix, o[3] >> 7, preferred, valid);
    }

    if ((o = nd_option(msg, len, 16, DNS_SERVER, 24))) {
        memcpy(net_cfg6.dns.b, o + 8, 16);
        net_cfg6.dns_left = net_is_v4(net_cfg6.dns) || ip6_multicast(net_cfg6.dns) ? 0 : net_read32(o + 4);
    }
}

void router_start(void) { solicits = wait = 0; }

/* Up to three questions, 4 s apart; later routers speak up on their own. */
void router_second(void) {
    if (net_cfg6.router_left) { solicits = wait = 0; return; }
    if (net_cfg6.addr[0].state != NET6_READY || solicits == 3 || wait-- > 0) return;
    uint8_t msg[16] = {133, [8] = ROUTER_MAC, [9] = 1};
    memcpy(msg + 10, net_status.mac, 6);
    icmp6_send(net_cfg6.addr[0].ip, (net_addr_t){{0xFF, 0x02, [15] = 2}}, msg, sizeof(msg));
    solicits++;
    wait = 3;
}
