/* Neighbour discovery: who has an address, and answering for ours. The cache is link/neighbour.c. */
#include "ip6_internal.h"

enum { SOURCE_MAC = 1, TARGET_MAC = 2 };

const uint8_t* nd_option(const uint8_t* msg, uint16_t len, uint16_t at, uint8_t kind, uint8_t size) {
    while (at + 8 <= len) {
        uint16_t n = (uint16_t)(msg[at + 1] * 8);
        if (!n || at + n > len) return 0;
        if (msg[at] == kind && n >= size) return msg + at;
        at = (uint16_t)(at + n);
    }
    return 0;
}

static int send(uint8_t type, uint8_t flags, net_addr_t src, net_addr_t dst, net_addr_t target, uint16_t len) {
    uint8_t msg[32];
    memset(msg, 0, sizeof(msg));
    msg[0] = type;
    msg[4] = flags;
    memcpy(msg + 8, target.b, 16);
    msg[24] = type == 135 ? SOURCE_MAC : TARGET_MAC;
    msg[25] = 1;
    memcpy(msg + 26, net_status.mac, 6);
    return icmp6_send(src, dst, msg, len);
}

int nd_solicit(net_addr_t target, int probe) {
    net_addr_t src = {{0}};
    if (!probe && !ip6_source(target, &src)) return -2;
    return send(135, 0, src, ip6_group_of(target), target, probe ? 24 : 32);     /* a probe has no sender to answer to */
}

void nd_solicited(net_addr_t src, const uint8_t* msg, uint16_t len) {
    if (len < 24) return;
    net_addr_t target;
    memcpy(target.b, msg + 8, 16);
    int slot = ip6_slot(target), probe = net_addr_none(src);
    if (slot < 0) return;
    if (net_cfg6.addr[slot].state == NET6_TRYING) {
        if (probe) ip6_taken(slot);          /* someone wants the same one at the same time */
        return;
    }
    const uint8_t* mac = nd_option(msg, len, 24, SOURCE_MAC, 8);
    if (mac && !probe) neigh_learn(src, mac + 2);
    net_addr_t all = {{0xFF, 0x02, [15] = 1}};
    send(136, probe ? 0x20 : 0x60, target, probe ? all : src, target, 32);
}

void nd_advertised(const uint8_t* msg, uint16_t len) {
    if (len < 24) return;
    net_addr_t target;
    memcpy(target.b, msg + 8, 16);
    int slot = ip6_slot(target);
    if (slot >= 0) {
        if (net_cfg6.addr[slot].state == NET6_TRYING) ip6_taken(slot);
        return;
    }
    const uint8_t* mac = nd_option(msg, len, 24, TARGET_MAC, 8);
    if (mac && !ip6_multicast(target) && !net_is_v4(target)) neigh_learn(target, mac + 2);
}
