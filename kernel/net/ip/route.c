/* Which way a packet goes: the choice between IPv4 and IPv6. */
#include "net_internal.h"

int net_source(net_addr_t dst, net_addr_t* src) {
    uint64_t fl = net_lock();
    int r = net_cfg.configured;
    if (!net_is_v4(dst)) r = ip6_source(dst, src);
    else *src = net_v4(net_cfg.ip);
    net_unlock(fl);
    return r;
}

net_addr_t net_next_hop(net_addr_t dst) {
    uint64_t fl = net_lock();
    net_addr_t hop = net_is_v4(dst) ? net_v4(ip_next_hop(net_to_v4(dst))) : ip6_next_hop(dst);
    net_unlock(fl);
    return hop;
}

int net_transmit(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len) {
    return net_is_v4(dst) ? ip_send(net_to_v4(dst), proto, payload, len)
                          : ip6_send(src, dst, proto, payload, len);
}
