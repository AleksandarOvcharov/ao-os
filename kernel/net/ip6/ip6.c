/* IPv6: packet construction, receive validation and dispatch. */
#include "ip6_internal.h"

static uint8_t tx_buf[NET_MAX_FRAME];   /* only touched with interrupts off */

int ip6_send(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len) {
    if (net_status.driver == NET_DRIVER_NONE || len > IP6_MOST) return -1;
    uint8_t mac[6] = {0x33, 0x33};
    if (ip6_multicast(dst)) {
        memcpy(mac + 2, dst.b + 12, 4);
    } else {
        net_addr_t hop = ip6_next_hop(dst);
        if (net_addr_none(hop)) return -2;
        int r = neigh_resolve(hop, mac);
        if (r != 0) return r;
    }

    uint64_t fl = net_irq_save();
    memcpy(tx_buf, mac, 6);
    memcpy(tx_buf + 6, net_status.mac, 6);
    *(uint16_t*)(tx_buf + 12) = net_bswap16(ETH_TYPE_IPV6);
    uint8_t* ip = tx_buf + 14;
    memset(ip, 0, 4);
    ip[0] = 0x60;
    *(uint16_t*)(ip + 4) = net_bswap16(len);
    ip[6] = proto;
    /* 255 proves to a neighbour that no router passed it on, and MLD (behind options, 0) must not leave the network. */
    ip[7] = proto == IP_PROTO_ICMPV6 ? 255 : proto == 0 ? 1 : 64;
    memcpy(ip + 8, src.b, 16);
    memcpy(ip + 24, dst.b, 16);
    memcpy(ip + 40, payload, len);
    int r = net_send_packet(tx_buf, (uint16_t)(14 + 40 + len));
    net_irq_restore(fl);
    return r;
}

void ip6_input(const uint8_t* frame, uint16_t len) {
    if (len < 54) return;
    const uint8_t* ip = frame + 14;
    const uint8_t* p = ip + 40;
    uint16_t left = net_read16(ip + 4);
    if ((ip[0] >> 4) != 6 || left > len - 54) { net_status.dropped++; return; }

    net_addr_t src, dst;
    memcpy(src.b, ip + 8, 16);
    memcpy(dst.b, ip + 24, 16);
    /* An IPv4 address in here would pass for a sender on the IPv4 side. */
    if (ip6_multicast(src) || net_is_v4(src)) { net_status.dropped++; return; }
    if (!net_cfg6.addr[0].state || !ip6_ours(dst)) return;      /* the first: IPv6 is off */

    /* Options for each hop (0), for the end (60) and a used-up route (43) say nothing we need.
     * No reassembly: a fragment (44) ends up below and is dropped. */
    uint8_t next = ip[6];
    while (next == 0 || next == 60 || next == 43) {
        if (left < 8) { net_status.dropped++; return; }
        uint16_t size = (uint16_t)((p[1] + 1) * 8);
        if (size > left || (next == 43 && p[3])) { net_status.dropped++; return; }
        next = p[0];
        p += size;
        left = (uint16_t)(left - size);
    }

    /* Without an address one can only ask whether it is free. */
    if (net_addr_none(src) && next != IP_PROTO_ICMPV6) { net_status.dropped++; return; }

    switch (next) {
    case IP_PROTO_ICMPV6: icmp6_input(src, dst, ip[7], p, left); break;
    case IP_PROTO_UDP:    udp_input(src, dst, p, left); break;
    case IP_PROTO_TCP:    if (!ip6_multicast(dst)) tcp_input(src, dst, p, left); break;
    default:              net_status.dropped++; break;
    }
}
