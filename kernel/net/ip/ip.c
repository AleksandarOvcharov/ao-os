/* IPv4: routing decision, packet construction, receive validation/dispatch. */
#include "net_internal.h"
#include "string.h"

static uint16_t ip_id;
static uint8_t tx_buf[NET_MAX_FRAME];   /* only touched with interrupts off */

int ip_on_link(uint32_t ip) {
    return ((ip ^ net_cfg.ip) & net_cfg.mask) == 0;
}

uint32_t ip_next_hop(uint32_t dst) {
    if (dst != 0xFFFFFFFFu && !ip_on_link(dst) && net_cfg.gateway) return net_cfg.gateway;
    return dst;
}

static int emit(const uint8_t* dst_mac, uint32_t src, uint32_t dst, uint8_t proto,
                const void* payload, uint16_t len) {
    if (len > 1480) return -1;
    uint64_t fl = net_irq_save();
    memcpy(tx_buf, dst_mac, 6);
    memcpy(tx_buf + 6, net_status.mac, 6);
    *(uint16_t*)(tx_buf + 12) = net_bswap16(ETH_TYPE_IPV4);
    uint8_t* ip = tx_buf + 14;
    ip[0] = 0x45;
    ip[1] = 0;
    *(uint16_t*)(ip + 2) = net_bswap16((uint16_t)(20 + len));
    *(uint16_t*)(ip + 4) = net_bswap16(++ip_id);
    *(uint16_t*)(ip + 6) = net_bswap16(0x4000);      /* DF */
    ip[8] = 64;
    ip[9] = proto;
    *(uint16_t*)(ip + 10) = 0;
    *(uint32_t*)(ip + 12) = net_bswap32(src);
    *(uint32_t*)(ip + 16) = net_bswap32(dst);
    *(uint16_t*)(ip + 10) = net_csum(ip, 20);
    memcpy(ip + 20, payload, len);
    int r = net_send_packet(tx_buf, (uint16_t)(14 + 20 + len));
    net_irq_restore(fl);
    return r;
}

int ip_send(uint32_t dst, uint8_t proto, const void* payload, uint16_t len) {
    if (net_status.driver == NET_DRIVER_NONE) return -1;
    if (dst == 0xFFFFFFFFu) return ip_send_broadcast(net_cfg.ip, proto, payload, len);
    uint8_t mac[6];
    int r = neigh_resolve(net_v4(ip_next_hop(dst)), mac);
    if (r != 0) return r == -1 ? -1 : -2;
    return emit(mac, net_cfg.ip, dst, proto, payload, len);
}

int ip_send_broadcast(uint32_t src, uint8_t proto, const void* payload, uint16_t len) {
    static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (net_status.driver == NET_DRIVER_NONE) return -1;
    return emit(bcast, src, 0xFFFFFFFFu, proto, payload, len);
}

void ip_input(const uint8_t* frame, uint16_t len) {
    if (len < 34) return;
    const uint8_t* ip = frame + 14;
    if ((ip[0] >> 4) != 4) { net_status.dropped++; return; }
    uint8_t ihl = (uint8_t)((ip[0] & 0x0F) * 4);
    if (ihl < 20 || len < 14 + ihl) return;
    uint16_t total = net_bswap16(*(const uint16_t*)(ip + 2));
    /* total is attacker-controlled: it must cover the header and fit the frame,
     * otherwise `total - ihl` underflows and checksums read past the buffer. */
    if (total < ihl) { net_status.dropped++; return; }
    if (14 + total > len) { net_status.dropped++; return; }
    if (net_csum(ip, ihl) != 0) { net_status.checksum_errors++; return; }

    /* No reassembly: drop fragments (offset != 0 or MF set). */
    uint16_t frag = net_bswap16(*(const uint16_t*)(ip + 6));
    if (frag & 0x3FFF) { net_status.dropped++; return; }

    uint32_t src = net_bswap32(*(const uint32_t*)(ip + 12));
    uint32_t dst = net_bswap32(*(const uint32_t*)(ip + 16));

    /* Before DHCP completes we have no address and must accept whatever the
     * server addresses to our MAC. Afterwards: unicast to us or broadcast. */
    if (net_cfg.configured) {
        uint32_t subnet_bcast = net_cfg.ip | ~net_cfg.mask;
        if (dst != net_cfg.ip && dst != 0xFFFFFFFFu && dst != subnet_bcast) return;
        /* Forged: the answer would go to everyone (RFC 1122, 3.2.1.3). */
        if (src == 0 || src >> 28 >= 14 || src == subnet_bcast) { net_status.dropped++; return; }
    }

    /* Only learn a MAC for on-link senders; for remote hosts the frame came
     * from the gateway, whose MAC is not theirs. */
    if (net_cfg.configured && ip_on_link(src)) arp_learn(src, frame + 6);

    switch (ip[9]) {
    case IP_PROTO_ICMP: icmp_input(ip, ihl, total); break;
    case IP_PROTO_UDP:  udp_input(net_v4(src), net_v4(dst), ip + ihl, (uint16_t)(total - ihl)); break;
    case IP_PROTO_TCP:
        if (net_cfg.configured && dst == net_cfg.ip) tcp_input(net_v4(src), net_v4(dst), ip + ihl, (uint16_t)(total - ihl));
        break;
    default: break;
    }
}
