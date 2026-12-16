/* The connection table, active open and closing. */
#include "tcp_internal.h"

tcp_conn_t tcp_conns[TCP_MAX_CONNS];

tcp_conn_t* tcp_get(int h) {
    if (h < 0 || h >= TCP_MAX_CONNS || !tcp_conns[h].in_use) return 0;
    return &tcp_conns[h];
}

int tcp_alloc(uint64_t owner) {
    int h = -1;
    uint64_t fl = net_irq_save();
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        if (tcp_conns[i].in_use) continue;
        memset(&tcp_conns[i], 0, sizeof(tcp_conns[i]));
        tcp_conns[i].in_use = 1;
        tcp_conns[i].owner = owner;
        tcp_conns[i].listener = -1;
        h = i;
        break;
    }
    net_irq_restore(fl);
    return h;
}

static void free_conn(tcp_conn_t* c) {
    c->in_use = 0;
    c->state = TCP_CLOSED;
}

int net_tcp_open(uint32_t ip, uint16_t port) { return net_tcp_open_for(ip, port, 0); }

int net_tcp_open_for(uint32_t ip, uint16_t port, uint64_t owner) {
    if (net_status.driver == NET_DRIVER_NONE || !net_cfg.configured) return NET_TCP_ERR_NO_NIC;
    net_poll();

    int h = tcp_alloc(owner);
    if (h < 0) return NET_TCP_ERR_NO_SLOT;

    tcp_conn_t* c = &tcp_conns[h];
    c->remote_ip = ip;
    c->remote_port = port;
    for (;;) {                                   /* pick an unused ephemeral port */
        uint16_t p = (uint16_t)(49152 + (net_rand32() % 16000));
        int clash = 0;
        for (int i = 0; i < TCP_MAX_CONNS; i++)
            if (i != h && tcp_conns[i].in_use && tcp_conns[i].local_port == p) clash = 1;
        if (!clash) { c->local_port = p; break; }
    }
    c->iss = net_rand32();
    c->snd_una = c->iss;
    c->snd_nxt = c->iss + 1;
    c->snd_max = c->snd_nxt;
    c->mss = 536;
    c->state = TCP_SYN_SENT;

    for (int attempt = 0; attempt < 4; attempt++) {
        int r = tcp_send_seg(c, TCP_FLAG_SYN, c->iss, 0, 0);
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

void net_tcp_release(int h) {
    tcp_conn_t* c = tcp_get(h);
    if (!c) return;
    if (c->state == TCP_ESTABLISHED || c->state == TCP_CLOSE_WAIT) {
        uint32_t fin_seq = c->snd_nxt;
        c->snd_nxt++;
        c->snd_max = c->snd_nxt;
        c->state = (c->state == TCP_ESTABLISHED) ? TCP_FIN_WAIT_1 : TCP_LAST_ACK;
        tcp_send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, fin_seq, 0, 0);
        uint32_t end = timer_get_ticks() + 200;
        uint32_t resend = timer_get_ticks() + 100;
        while (net_time_before(timer_get_ticks(), end)) {
            net_poll();
            /* In FIN_WAIT_2 keep waiting for the peer's FIN: freeing early
             * would answer it with a RST, which can discard what we sent. */
            if (c->state == TCP_CLOSED) break;
            if (c->state != TCP_FIN_WAIT_2 && !net_time_before(timer_get_ticks(), resend)) {
                tcp_send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, fin_seq, 0, 0);
                resend = end;
            }
            asm volatile("pause");
        }
    }
    free_conn(c);
}

/* Used when nobody can wait: a killed process, a listener going away. */
void tcp_abort(tcp_conn_t* c) {
    if (c->state != TCP_CLOSED && c->state != TCP_SYN_SENT &&
        arp_cached_or_request(ip_next_hop(c->remote_ip)))
        tcp_send_seg(c, TCP_FLAG_RST | TCP_FLAG_ACK, c->snd_nxt, 0, 0);
    free_conn(c);
}
