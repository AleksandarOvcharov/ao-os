/* Building and sending segments. */
#include "tcp_internal.h"

static uint16_t rx_window(const tcp_conn_t* c) {
    return (uint16_t)(TCP_RX_SIZE - c->rx_count);
}

/* Builds and sends one segment for connection c, with up to TCP_MSS bytes. */
int tcp_send_seg(tcp_conn_t* c, uint8_t flags, uint32_t seq, const void* payload, uint16_t plen) {
    uint8_t opts = (flags & TCP_FLAG_SYN) ? 4 : 0;
    uint16_t hdr = (uint16_t)(20 + opts);
    uint16_t tcp_len = (uint16_t)(hdr + plen);
    uint8_t seg[24 + TCP_MSS];

    memset(seg, 0, hdr);
    *(uint16_t*)(seg + 0) = net_bswap16(c->local_port);
    *(uint16_t*)(seg + 2) = net_bswap16(c->remote_port);
    *(uint32_t*)(seg + 4) = net_bswap32(seq);
    *(uint32_t*)(seg + 8) = net_bswap32((flags & TCP_FLAG_ACK) ? c->rcv_nxt : 0);
    seg[12] = (uint8_t)((hdr / 4) << 4);
    seg[13] = flags;
    *(uint16_t*)(seg + 14) = net_bswap16(rx_window(c));
    if (opts) {
        seg[20] = 2; seg[21] = 4;                         /* MSS option */
        *(uint16_t*)(seg + 22) = net_bswap16(tcp_mss(c->remote));
    }
    if (plen) memcpy(seg + hdr, payload, plen);
    *(uint16_t*)(seg + 16) = net_l4_csum(c->local, c->remote, IP_PROTO_TCP, seg, tcp_len);
    return net_transmit(c->local, c->remote, IP_PROTO_TCP, seg, tcp_len);
}

void tcp_send_ack(tcp_conn_t* c) { tcp_send_seg(c, TCP_FLAG_ACK, c->snd_nxt, 0, 0); }

/* Reply RST to a segment that matches no connection (RFC 793, "reset generation"). */
void tcp_send_rst_for(net_addr_t src, net_addr_t dst, uint16_t sport, uint16_t dport,
                         uint32_t seg_seq, uint32_t seg_ack, uint8_t flags, uint32_t seg_len) {
    uint8_t seg[20];
    memset(seg, 0, sizeof(seg));
    *(uint16_t*)(seg + 0) = net_bswap16(dport);
    *(uint16_t*)(seg + 2) = net_bswap16(sport);
    seg[12] = 5 << 4;
    if (flags & TCP_FLAG_ACK) {
        *(uint32_t*)(seg + 4) = net_bswap32(seg_ack);
        seg[13] = TCP_FLAG_RST;
    } else {
        *(uint32_t*)(seg + 8) = net_bswap32(seg_seq + seg_len);
        seg[13] = TCP_FLAG_RST | TCP_FLAG_ACK;
    }
    *(uint16_t*)(seg + 16) = net_l4_csum(dst, src, IP_PROTO_TCP, seg, sizeof(seg));
    net_transmit(dst, src, IP_PROTO_TCP, seg, sizeof(seg));
}
