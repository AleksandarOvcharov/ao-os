/* TCP client stack.
 *
 * Up to TCP_MAX_CONNS simultaneous active-open connections, each with an
 * 8 KiB receive buffer and a real advertised window (flow control).
 *
 * Implemented: three-way handshake with SYN retry/backoff and MSS option,
 * stop-and-wait data transmission with retransmission and exponential
 * backoff (segments up to the peer's MSS, respecting its window), duplicate/
 * overlap trimming and duplicate ACKs on the receive side, FIN with data in
 * the same segment, half-close (CLOSE_WAIT), simultaneous close, RST
 * handling and RST replies for segments to unknown connections.
 *
 * Not implemented: listening sockets, out-of-order reassembly (the peer
 * retransmits), sliding-window sends, congestion control, TIME_WAIT (the
 * slot is freed immediately), window scaling/SACK/timestamps. */
#include "net_internal.h"
#include "string.h"
#include "klog.h"

#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10

#define TCP_MAX_CONNS 4
#define TCP_RX_SIZE   8192
#define TCP_MSS       1460

typedef enum {
    TCP_CLOSED = 0,
    TCP_SYN_SENT,
    TCP_ESTABLISHED,
    TCP_FIN_WAIT_1,
    TCP_FIN_WAIT_2,
    TCP_CLOSE_WAIT,
    TCP_CLOSING,
    TCP_LAST_ACK
} tcp_state_t;

typedef struct {
    int in_use;
    tcp_state_t state;
    uint16_t local_port, remote_port;
    uint32_t remote_ip;
    uint32_t iss, snd_una, snd_nxt, snd_wnd;
    uint32_t rcv_nxt;
    uint16_t mss;
    int fin_received;
    int reset;
    uint8_t rx[TCP_RX_SIZE];
    uint32_t rx_head, rx_tail, rx_count;
} tcp_conn_t;

static tcp_conn_t conns[TCP_MAX_CONNS];
static int current = -1;   /* connection used by the legacy tcp-* shell commands */

static int seq_lt(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
static int seq_le(uint32_t a, uint32_t b) { return (int32_t)(a - b) <= 0; }

static tcp_conn_t* get(int h) {
    if (h < 0 || h >= TCP_MAX_CONNS || !conns[h].in_use) return 0;
    return &conns[h];
}

static uint16_t rx_window(const tcp_conn_t* c) {
    return (uint16_t)(TCP_RX_SIZE - c->rx_count);
}

/* Builds and sends one segment for connection c. */
static int send_seg(tcp_conn_t* c, uint8_t flags, uint32_t seq, const void* payload, uint16_t plen) {
    uint8_t opts = (flags & TCP_FLAG_SYN) ? 4 : 0;
    uint16_t hdr = (uint16_t)(20 + opts);
    uint16_t tcp_len = (uint16_t)(hdr + plen);
    uint8_t seg[tcp_len];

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
        *(uint16_t*)(seg + 22) = net_bswap16(TCP_MSS);
    }
    if (plen) memcpy(seg + hdr, payload, plen);
    *(uint16_t*)(seg + 16) = net_l4_csum(net_cfg.ip, c->remote_ip, IP_PROTO_TCP, seg, tcp_len);
    return ip_send(c->remote_ip, IP_PROTO_TCP, seg, tcp_len);
}

static void send_ack(tcp_conn_t* c) { send_seg(c, TCP_FLAG_ACK, c->snd_nxt, 0, 0); }

/* Reply RST to a segment that matches no connection (RFC 793, "reset generation"). */
static void send_rst_for(uint32_t src_ip, uint16_t sport, uint16_t dport,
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
    *(uint16_t*)(seg + 16) = net_l4_csum(net_cfg.ip, src_ip, IP_PROTO_TCP, seg, sizeof(seg));
    ip_send(src_ip, IP_PROTO_TCP, seg, sizeof(seg));
}

static void free_conn(tcp_conn_t* c) {
    c->in_use = 0;
    c->state = TCP_CLOSED;
}

void tcp_input(const uint8_t* ip, uint8_t ihl, uint16_t total) {
    uint16_t tcp_len = (uint16_t)(total - ihl);
    if (tcp_len < 20) { net_status.dropped++; return; }
    const uint8_t* tcp = ip + ihl;
    uint8_t off = (uint8_t)((tcp[12] >> 4) * 4);
    if (off < 20 || off > tcp_len) { net_status.dropped++; return; }

    uint32_t src_ip = net_bswap32(*(const uint32_t*)(ip + 12));
    uint32_t dst_ip = net_bswap32(*(const uint32_t*)(ip + 16));
    if (net_l4_csum(src_ip, dst_ip, IP_PROTO_TCP, tcp, tcp_len) != 0) {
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
        if (conns[i].in_use && conns[i].state != TCP_CLOSED &&
            conns[i].remote_ip == src_ip && conns[i].remote_port == sport &&
            conns[i].local_port == dport) { c = &conns[i]; break; }
    }
    if (!c) {
        if (!(flags & TCP_FLAG_RST) && net_cfg.configured)
            send_rst_for(src_ip, sport, dport, seg_seq, seg_ack, flags,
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
            /* Peer MSS option, if present. */
            uint16_t mss = 536;
            for (uint8_t i = 20; i + 1 < off;) {
                uint8_t kind = tcp[i];
                if (kind == 0) break;
                if (kind == 1) { i++; continue; }
                uint8_t l = tcp[i + 1];
                if (l < 2 || i + l > off) break;
                if (kind == 2 && l == 4) mss = net_bswap16(*(const uint16_t*)(tcp + i + 2));
                i = (uint8_t)(i + l);
            }
            c->mss = mss > TCP_MSS ? TCP_MSS : (mss < 64 ? 64 : mss);
            c->state = TCP_ESTABLISHED;
            send_ack(c);
        }
        return;
    }

    if (flags & TCP_FLAG_RST) {
        c->reset = 1;
        c->state = TCP_CLOSED;
        return;
    }

    /* ACK processing. */
    if (flags & TCP_FLAG_ACK) {
        if (seq_le(c->snd_una, seg_ack) && seq_le(seg_ack, c->snd_nxt)) {
            c->snd_una = seg_ack;
            c->snd_wnd = win;
        }
        int our_fin_acked = (c->snd_una == c->snd_nxt);
        if (c->state == TCP_FIN_WAIT_1 && our_fin_acked) c->state = TCP_FIN_WAIT_2;
        else if ((c->state == TCP_LAST_ACK || c->state == TCP_CLOSING) && our_fin_acked) {
            c->state = TCP_CLOSED;
            return;
        }
    }

    /* Data / FIN. Only meaningful while we can still receive. */
    if (c->state != TCP_ESTABLISHED && c->state != TCP_FIN_WAIT_1 && c->state != TCP_FIN_WAIT_2) {
        if (plen || fin) send_ack(c);
        return;
    }

    uint32_t seq = seg_seq;
    if (seq_lt(seq, c->rcv_nxt)) {
        uint32_t dup = c->rcv_nxt - seq;
        if (dup >= plen + (uint32_t)fin) { send_ack(c); return; }   /* pure duplicate / keepalive */
        uint32_t skip = dup < plen ? dup : plen;
        payload += skip;
        plen -= skip;
        seq = c->rcv_nxt;
    }
    if (seq != c->rcv_nxt) { send_ack(c); return; }                 /* gap: ask for retransmit */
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
        else if (c->state == TCP_FIN_WAIT_1) c->state = (c->snd_una == c->snd_nxt) ? TCP_CLOSED : TCP_CLOSING;
        else if (c->state == TCP_FIN_WAIT_2) c->state = TCP_CLOSED;
    }
    send_ack(c);
}

/* ── Public API ───────────────────────────────────────────────────────── */

int net_tcp_open(uint32_t ip, uint16_t port) {
    if (net_status.driver != NET_DRIVER_NE2000 || !net_cfg.configured) return NET_TCP_ERR_NO_NIC;
    net_poll();

    int h = -1;
    for (int i = 0; i < TCP_MAX_CONNS; i++) if (!conns[i].in_use) { h = i; break; }
    if (h < 0) return NET_TCP_ERR_NO_SLOT;

    tcp_conn_t* c = &conns[h];
    memset(c, 0, sizeof(*c));
    c->in_use = 1;
    c->remote_ip = ip;
    c->remote_port = port;
    for (;;) {                                   /* pick an unused ephemeral port */
        uint16_t p = (uint16_t)(49152 + (net_rand32() % 16000));
        int clash = 0;
        for (int i = 0; i < TCP_MAX_CONNS; i++)
            if (i != h && conns[i].in_use && conns[i].local_port == p) clash = 1;
        if (!clash) { c->local_port = p; break; }
    }
    c->iss = net_rand32();
    c->snd_una = c->iss;
    c->snd_nxt = c->iss + 1;
    c->mss = 536;
    c->state = TCP_SYN_SENT;

    for (int attempt = 0; attempt < 4; attempt++) {
        int r = send_seg(c, TCP_FLAG_SYN, c->iss, 0, 0);
        if (r == -1) { free_conn(c); return NET_TCP_ERR_NO_NIC; }
        if (r == -2) { free_conn(c); return NET_TCP_ERR_ROUTE; }
        uint32_t end = timer_get_ticks() + (100u << attempt);   /* 1s, 2s, 4s, 8s */
        while (net_time_before(timer_get_ticks(), end)) {
            net_poll();
            if (c->state == TCP_ESTABLISHED) return h;
            if (c->reset) { free_conn(c); return NET_TCP_ERR_REFUSED; }
            asm volatile("pause");
        }
    }
    free_conn(c);
    return NET_TCP_ERR_TIMEOUT;
}

int net_tcp_write(int h, const void* data, uint32_t len) {
    tcp_conn_t* c = get(h);
    if (!c || !data || len == 0) return -1;
    if (c->state != TCP_ESTABLISHED && c->state != TCP_CLOSE_WAIT) return -1;

    const uint8_t* p = (const uint8_t*)data;
    uint32_t sent = 0;
    while (sent < len) {
        /* Wait (up to 5 s) for the peer to open its window. */
        uint32_t wend = timer_get_ticks() + 500;
        while (c->snd_wnd == 0 && net_time_before(timer_get_ticks(), wend)) {
            net_poll();
            if (c->reset || c->state == TCP_CLOSED) return sent ? (int)sent : -1;
            asm volatile("pause");
        }
        uint32_t chunk = len - sent;
        if (chunk > c->mss) chunk = c->mss;
        if (chunk > c->snd_wnd) chunk = c->snd_wnd;
        if (chunk == 0) return sent ? (int)sent : -1;

        uint32_t seq0 = c->snd_nxt;
        if (send_seg(c, TCP_FLAG_PSH | TCP_FLAG_ACK, seq0, p + sent, (uint16_t)chunk) < 0)
            return sent ? (int)sent : -1;
        c->snd_nxt = seq0 + chunk;

        int tries = 0;
        uint32_t deadline = timer_get_ticks() + 100;
        while (c->snd_una != c->snd_nxt) {
            net_poll();
            if (c->reset || c->state == TCP_CLOSED) return sent ? (int)sent : -1;
            if (!net_time_before(timer_get_ticks(), deadline)) {
                if (++tries >= 6) return sent ? (int)sent : -1;
                send_seg(c, TCP_FLAG_PSH | TCP_FLAG_ACK, seq0, p + sent, (uint16_t)chunk);
                deadline = timer_get_ticks() + (100u << (tries < 3 ? tries : 3));
            }
            asm volatile("pause");
        }
        sent += chunk;
    }
    return (int)sent;
}

int net_tcp_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks) {
    tcp_conn_t* c = get(h);
    if (!c || !buf || max == 0) return -1;
    uint32_t end = timer_get_ticks() + timeout_ticks;
    for (;;) {
        if (c->rx_count == 0) net_poll();
        if (c->rx_count > 0) {
            uint8_t* out = (uint8_t*)buf;
            uint64_t fl = net_irq_save();
            uint32_t free_before = TCP_RX_SIZE - c->rx_count;
            uint32_t n = 0;
            while (n < max && c->rx_count > 0) {
                out[n++] = c->rx[c->rx_tail];
                c->rx_tail = (c->rx_tail + 1) % TCP_RX_SIZE;
                c->rx_count--;
            }
            uint32_t free_after = TCP_RX_SIZE - c->rx_count;
            net_irq_restore(fl);
            /* Re-open a (nearly) closed window so the peer doesn't stall. */
            if (free_before < c->mss && free_after >= c->mss &&
                (c->state == TCP_ESTABLISHED || c->state == TCP_FIN_WAIT_1 || c->state == TCP_FIN_WAIT_2))
                send_ack(c);
            return (int)n;
        }
        if (c->fin_received || c->reset || c->state == TCP_CLOSED) return -1;
        if (!net_time_before(timer_get_ticks(), end)) return 0;
        asm volatile("pause");
    }
}

void net_tcp_release(int h) {
    tcp_conn_t* c = get(h);
    if (!c) return;
    if (c->state == TCP_ESTABLISHED || c->state == TCP_CLOSE_WAIT) {
        uint32_t fin_seq = c->snd_nxt;
        c->snd_nxt++;
        c->state = (c->state == TCP_ESTABLISHED) ? TCP_FIN_WAIT_1 : TCP_LAST_ACK;
        send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, fin_seq, 0, 0);
        uint32_t end = timer_get_ticks() + 200;
        uint32_t resend = timer_get_ticks() + 100;
        while (net_time_before(timer_get_ticks(), end)) {
            net_poll();
            if (c->state == TCP_CLOSED || c->state == TCP_FIN_WAIT_2) break;
            if (!net_time_before(timer_get_ticks(), resend)) {
                send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, fin_seq, 0, 0);
                resend = end;
            }
            asm volatile("pause");
        }
    }
    free_conn(c);
    if (current == h) current = -1;
}

/* ── Legacy single-connection API used by the tcp-* shell commands ────── */

int net_tcp_connect(uint32_t ip, uint16_t port) {
    if (current >= 0) net_tcp_release(current);
    int h = net_tcp_open(ip, port);
    if (h >= 0) { current = h; return 1; }
    if (h == NET_TCP_ERR_NO_NIC) return -1;
    return 0;
}

int net_tcp_send(const char* data, uint16_t len) {
    if (!data || len == 0 || current < 0) return -1;
    return net_tcp_write(current, data, len);
}

int net_tcp_recv(char* buf, uint32_t max) {
    if (!buf || max == 0) return -1;
    int n = current >= 0 ? net_tcp_read(current, buf, max - 1, 0) : 0;
    if (n < 0) n = 0;
    buf[n] = '\0';
    return n;
}

void net_tcp_close(void) {
    if (current >= 0) net_tcp_release(current);
    current = -1;
}

static const char* state_name(tcp_state_t s) {
    switch (s) {
    case TCP_CLOSED: return "CLOSED";
    case TCP_SYN_SENT: return "SYN_SENT";
    case TCP_ESTABLISHED: return "ESTABLISHED";
    case TCP_FIN_WAIT_1: return "FIN_WAIT_1";
    case TCP_FIN_WAIT_2: return "FIN_WAIT_2";
    case TCP_CLOSE_WAIT: return "CLOSE_WAIT";
    case TCP_CLOSING: return "CLOSING";
    case TCP_LAST_ACK: return "LAST_ACK";
    default: return "UNKNOWN";
    }
}

int net_format_tcp_status(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    tcp_conn_t* c = get(current);
    net_append_str(buffer, &pos, max_size, "state=");
    net_append_str(buffer, &pos, max_size, c ? state_name(c->state) : "CLOSED");
    if (c) {
        net_append_str(buffer, &pos, max_size, " local_port=");
        net_append_u32(buffer, &pos, max_size, c->local_port);
        net_append_str(buffer, &pos, max_size, " remote=");
        net_append_ip(buffer, &pos, max_size, c->remote_ip);
        net_append_str(buffer, &pos, max_size, ":");
        net_append_u32(buffer, &pos, max_size, c->remote_port);
        net_append_str(buffer, &pos, max_size, " buffered=");
        net_append_u32(buffer, &pos, max_size, c->rx_count);
        if (c->fin_received) net_append_str(buffer, &pos, max_size, " peer-closed");
    }
    net_append_str(buffer, &pos, max_size, "\n");
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
