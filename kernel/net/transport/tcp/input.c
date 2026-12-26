/* Segment reception: validation, ACK bookkeeping, data and state changes. */
#include "tcp_internal.h"

/* The peer's MSS option of a SYN, clamped to what we can send. */
uint16_t tcp_parse_mss(const uint8_t* tcp, uint8_t off, uint16_t most) {
    uint16_t mss = 536;
    for (uint8_t i = 20; i + 1 < off;) {
        uint8_t kind = tcp[i];
        if (kind == 0) break;
        if (kind == 1) { i++; continue; }
        uint8_t l = tcp[i + 1];
        if (l < 2 || i + l > off) break;
        if (kind == 2 && l == 4) mss = net_read16(tcp + i + 2);
        i = (uint8_t)(i + l);
    }
    return mss > most ? most : (mss < 64 ? 64 : mss);
}

void tcp_input(net_addr_t src, net_addr_t dst, const uint8_t* tcp, uint16_t tcp_len) {
    if (tcp_len < 20) { net_status.dropped++; return; }
    uint8_t off = (uint8_t)((tcp[12] >> 4) * 4);
    if (off < 20 || off > tcp_len) { net_status.dropped++; return; }

    if (net_l4_csum(src, dst, IP_PROTO_TCP, tcp, tcp_len) != 0) {
        net_status.checksum_errors++;
        return;
    }

    uint16_t sport = net_bswap16(*(const uint16_t*)(tcp + 0));
    uint16_t dport = net_bswap16(*(const uint16_t*)(tcp + 2));
    uint32_t seg_seq = net_bswap32(*(const uint32_t*)(tcp + 4));
    uint32_t seg_ack = net_bswap32(*(const uint32_t*)(tcp + 8));
    uint8_t flags = tcp[13];
    uint16_t win = net_bswap16(*(const uint16_t*)(tcp + 14));
    const uint8_t* payload = tcp + off;
    uint32_t plen = (uint32_t)(tcp_len - off);
    int fin = (flags & TCP_FLAG_FIN) != 0;

    tcp_conn_t* c = 0;
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (tcp_conns[i].in_use && tcp_conns[i].state != TCP_CLOSED &&
            tcp_conns[i].remote_port == sport && tcp_conns[i].local_port == dport &&
            net_addr_eq(tcp_conns[i].remote, src)) { c = &tcp_conns[i]; break; }
    }
    if (!c) {
        if (!fw_in(FW_TCP, src, dport)) return;        /* without a RST: that would tell there is a computer */
        if (tcp_listen_input(tcp, off, src, dst, sport, dport)) return;
        if (!(flags & TCP_FLAG_RST))
            tcp_send_rst_for(src, dst, sport, dport, seg_seq, seg_ack, flags,
                         plen + ((flags & TCP_FLAG_SYN) ? 1 : 0) + (uint32_t)fin);
        return;
    }

    if (c->state == TCP_SYN_SENT) {
        if (flags & TCP_FLAG_RST) {
            if ((flags & TCP_FLAG_ACK) && seg_ack == c->snd_nxt) { c->reset = 1; c->state = TCP_CLOSED; }
            return;
        }
        if ((flags & TCP_FLAG_SYN) && (flags & TCP_FLAG_ACK) && seg_ack == c->snd_nxt) {
            c->rcv_nxt = seg_seq + 1;
            c->snd_una = seg_ack;
            c->snd_wnd = win;
            c->mss = tcp_parse_mss(tcp, off, tcp_mss(src));
            c->state = TCP_ESTABLISHED;
            tcp_send_ack(c);
        }
        return;
    }

    if (flags & TCP_FLAG_RST) {
        if (seg_seq != c->rcv_nxt) return;      /* a blind guess must not end the connection */
        c->reset = 1;
        c->state = TCP_CLOSED;
        return;
    }

    if (c->state == TCP_SYN_RCVD) {
        if (flags & TCP_FLAG_SYN) {                 /* our SYN-ACK was lost */
            tcp_send_seg(c, TCP_FLAG_SYN | TCP_FLAG_ACK, c->iss, 0, 0);
            return;
        }
        if (!(flags & TCP_FLAG_ACK) || seg_ack != c->snd_nxt) return;
        c->snd_una = seg_ack;
        c->snd_wnd = win;
        c->state = TCP_ESTABLISHED;                 /* data may ride along */
    }

    /* ACK processing. */
    if (flags & TCP_FLAG_ACK) {
        if (seg_ack - c->snd_una <= c->snd_max - c->snd_una) {      /* not seq_le: a number 2^31 away is on both sides */
            /* A duplicate ACK says a later segment arrived but not the next one. */
            if (seg_ack == c->snd_una && seg_ack != c->snd_max && !plen && !fin && win == c->snd_wnd)
                c->dup_acks++;
            else if (seg_ack != c->snd_una)
                c->dup_acks = 0;
            c->snd_una = seg_ack;
            c->snd_wnd = win;
        }
        int our_fin_acked = (c->snd_una == c->snd_max);
        if (c->state == TCP_FIN_WAIT_1 && our_fin_acked) c->state = TCP_FIN_WAIT_2;
        else if ((c->state == TCP_LAST_ACK || c->state == TCP_CLOSING) && our_fin_acked) {
            c->state = TCP_CLOSED;
            return;
        }
        if (c->queued) tcp_work(c);
    }

    /* Data / FIN. Only meaningful while we can still receive. */
    if (c->state != TCP_ESTABLISHED && c->state != TCP_FIN_WAIT_1 && c->state != TCP_FIN_WAIT_2) {
        if (plen || fin) tcp_send_ack(c);
        return;
    }

    uint32_t seq = seg_seq;
    if (seq_lt(seq, c->rcv_nxt)) {
        uint32_t dup = c->rcv_nxt - seq;
        if (dup >= plen + (uint32_t)fin) { tcp_send_ack(c); return; }   /* pure duplicate / keepalive */
        uint32_t skip = dup < plen ? dup : plen;
        payload += skip;
        plen -= skip;
        seq = c->rcv_nxt;
    }
    if (seq != c->rcv_nxt) { tcp_send_ack(c); return; }                 /* gap: ask for retransmit */
    if (plen == 0 && !fin) return;                                  /* bare ACK */

    uint32_t space = TCP_RX_SIZE - c->rx_count;
    uint32_t n = plen < space ? plen : space;
    for (uint32_t i = 0; i < n; i++) {
        c->rx[c->rx_head] = payload[i];
        c->rx_head = (c->rx_head + 1) % TCP_RX_SIZE;
    }
    c->rx_count += n;
    c->rcv_nxt += n;

    if (n == plen && fin) {                                          /* all data in, FIN is next */
        c->rcv_nxt++;
        c->fin_received = 1;
        if (c->state == TCP_ESTABLISHED) c->state = TCP_CLOSE_WAIT;
        else if (c->state == TCP_FIN_WAIT_1) c->state = (c->snd_una == c->snd_max) ? TCP_CLOSED : TCP_CLOSING;
        else if (c->state == TCP_FIN_WAIT_2) c->state = TCP_CLOSED;
    }
    tcp_send_ack(c);
}

/* Only for a connection being opened: a forged message must not end one that works. */
void tcp_unreachable(net_addr_t dst, uint16_t port, uint16_t dport, uint32_t seq) {
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        tcp_conn_t* c = &tcp_conns[i];
        if (!c->in_use || c->state != TCP_SYN_SENT || c->local_port != port || c->remote_port != dport ||
            c->iss != seq || !net_addr_eq(c->remote, dst)) continue;
        c->reset = 1;
        c->state = TCP_CLOSED;
    }
}
