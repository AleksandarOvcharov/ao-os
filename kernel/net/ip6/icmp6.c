/* ICMPv6: errors, echo, and telling switches which groups we listen to (MLDv2). */
#include "ip6_internal.h"

enum { UNREACHABLE = 1, ECHO = 128, ECHO_REPLY, MLD_QUERY, ROUTER_ADVERT = 134, NEIGHBOUR_SOLICIT, NEIGHBOUR_ADVERT, MLD_REPORT = 143 };

int mld_due;

int icmp6_send(net_addr_t src, net_addr_t dst, uint8_t* msg, uint16_t len) {
    msg[2] = msg[3] = 0;
    *(uint16_t*)(msg + 2) = net_l4_csum(src, dst, IP_PROTO_ICMPV6, msg, len);
    return ip6_send(src, dst, IP_PROTO_ICMPV6, msg, len);
}

static void echo(net_addr_t src, net_addr_t dst, const uint8_t* msg, uint16_t len) {
    static uint8_t reply[IP6_MOST];          /* only used from the RX loop (non-reentrant) */
    if (len > sizeof(reply) || (ip6_multicast(dst) && !ip6_source(src, &dst))) return;
    memcpy(reply, msg, len);
    reply[0] = ECHO_REPLY;
    icmp6_send(dst, src, reply, len);
}

/* The message carries the start of the packet that did not arrive: 40 bytes of header and 8 of TCP. */
static void unreachable(const uint8_t* msg, uint16_t len) {
    if (len < 8 + 40 + 8 || msg[8 + 6] != IP_PROTO_TCP) return;
    net_addr_t dst;
    memcpy(dst.b, msg + 8 + 24, 16);
    const uint8_t* tcp = msg + 8 + 40;
    tcp_unreachable(dst, net_read16(tcp), net_read16(tcp + 2), net_read32(tcp + 4));
}

void icmp6_input(net_addr_t src, net_addr_t dst, uint8_t hops, const uint8_t* msg, uint16_t len) {
    if (len < 8) { net_status.dropped++; return; }
    if (net_l4_csum(src, dst, IP_PROTO_ICMPV6, msg, len) != 0) { net_status.checksum_errors++; return; }
    int near = hops == 255 && msg[1] == 0;   /* no router passed it on, so it is from this network */

    switch (msg[0]) {
    case UNREACHABLE:       unreachable(msg, len); break;
    case ECHO:              if (fw_in(FW_PING, src, 0)) echo(src, dst, msg, len); break;
    case ECHO_REPLY:        icmp_answered(src, net_read16(msg + 6)); break;
    case MLD_QUERY:         mld_due = 1; break;
    case ROUTER_ADVERT:     if (near) router_advertised(src, msg, len); break;
    case NEIGHBOUR_SOLICIT: if (near) nd_solicited(src, msg, len); break;
    case NEIGHBOUR_ADVERT:  if (near) nd_advertised(msg, len); break;
    default: break;
    }
}

void mld_report(void) {
    static const uint8_t options[8] = {IP_PROTO_ICMPV6, 0, 5, 2, 0, 0, 1, 0};     /* "routers, look at this" */
    uint8_t packet[8 + 8 + NET6_ADDRS * 20];
    uint8_t* msg = packet + 8;
    net_addr_t all = {{0xFF, 0x02, [15] = 0x16}}, src = {{0}};
    uint16_t len = 8;

    memset(packet, 0, sizeof(packet));
    memcpy(packet, options, 8);
    msg[0] = MLD_REPORT;
    for (int i = 0; i < NET6_ADDRS; i++) {
        if (!net_cfg6.addr[i].state) continue;
        net_addr_t group = ip6_group_of(net_cfg6.addr[i].ip);
        msg[len] = 4;                        /* from now on, from any sender */
        memcpy(msg + len + 4, group.b, 16);
        len = (uint16_t)(len + 20);
        msg[7]++;
    }
    if (net_cfg6.addr[0].state == NET6_READY) src = net_cfg6.addr[0].ip;
    *(uint16_t*)(msg + 2) = net_l4_csum(src, all, IP_PROTO_ICMPV6, msg, len);
    if (ip6_send(src, all, 0, packet, (uint16_t)(8 + len)) == 0) mld_due = 0;
}
