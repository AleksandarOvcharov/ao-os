/* Passive open: listening ports, the handshake of incoming connections and
 * handing them to accept. A connection is owned by the listener's process
 * from its first SYN, so it is cleaned up with it. */
#include "tcp_internal.h"

#define SYN_RCVD_TICKS 1000   /* give up on a handshake after 10 s */

tcp_listener_t tcp_listeners[TCP_MAX_LISTENERS];

static tcp_listener_t* listener_get(int l) {
    if (l < 0 || l >= TCP_MAX_LISTENERS || !tcp_listeners[l].in_use) return 0;
    return &tcp_listeners[l];
}

int net_tcp_listen(uint16_t port, uint64_t owner) {
    if (net_status.driver == NET_DRIVER_NONE) return NET_TCP_ERR_NO_NIC;
    if (port == 0) return NET_TCP_ERR_IN_USE;

    uint64_t fl = net_irq_save();
    int slot = -1, taken = 0;
    for (int i = 0; i < TCP_MAX_LISTENERS; i++) {
        if (!tcp_listeners[i].in_use) { if (slot < 0) slot = i; }
        else if (tcp_listeners[i].port == port) taken = 1;
    }
    if (!taken && slot >= 0) {
        tcp_listeners[slot].in_use = 1;
        tcp_listeners[slot].port = port;
        tcp_listeners[slot].owner = owner;
    }
    net_irq_restore(fl);
    if (taken) return NET_TCP_ERR_IN_USE;
    return slot >= 0 ? slot : NET_TCP_ERR_NO_SLOT;
}

/* Frees connections of listener l that died before anyone accepted them. */
static void reap(int l) {
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        tcp_conn_t* c = &tcp_conns[i];
        if (!c->in_use || c->listener != l) continue;
        if (c->state == TCP_CLOSED) c->in_use = 0;
        else if (c->state == TCP_SYN_RCVD &&
                 !net_time_before(timer_get_ticks(), c->created + SYN_RCVD_TICKS))
            c->in_use = 0;
    }
}

/* A segment for no existing connection. 1 = it was a connection request. */
int tcp_listen_input(const uint8_t* tcp, uint8_t off, net_addr_t src, net_addr_t dst, uint16_t sport, uint16_t dport) {
    if ((tcp[13] & (TCP_FLAG_SYN | TCP_FLAG_ACK | TCP_FLAG_RST)) != TCP_FLAG_SYN) return 0;
    int l = -1;
    for (int i = 0; i < TCP_MAX_LISTENERS; i++)
        if (tcp_listeners[i].in_use && tcp_listeners[i].port == dport) { l = i; break; }
    if (l < 0) return 0;

    reap(l);
    int pending = 0;
    for (int i = 0; i < TCP_MAX_CONNS; i++)
        if (tcp_conns[i].in_use && tcp_conns[i].listener == l) pending++;
    if (pending >= TCP_BACKLOG) return 1;          /* the peer will retry */
    int h = tcp_alloc(tcp_listeners[l].owner);
    if (h < 0) return 1;

    tcp_conn_t* c = &tcp_conns[h];
    c->listener = l;
    c->created = timer_get_ticks();
    c->remote = src;
    c->local = dst;
    c->remote_port = sport;
    c->local_port = dport;
    c->rcv_nxt = net_bswap32(*(const uint32_t*)(tcp + 4)) + 1;
    c->snd_wnd = net_bswap16(*(const uint16_t*)(tcp + 14));
    c->mss = tcp_parse_mss(tcp, off, tcp_mss(src));
    c->iss = net_rand32();
    c->snd_una = c->iss;
    c->snd_nxt = c->iss + 1;
    c->snd_max = c->snd_nxt;
    c->state = TCP_SYN_RCVD;
    tcp_send_seg(c, TCP_FLAG_SYN | TCP_FLAG_ACK, c->iss, 0, 0);
    return 1;
}

/* The connection that has waited longest for accept, or -1. */
static int oldest(int l) {
    int best = -1;
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        const tcp_conn_t* c = &tcp_conns[i];
        if (!c->in_use || c->listener != l) continue;
        if (c->state != TCP_ESTABLISHED && c->state != TCP_CLOSE_WAIT) continue;
        if (best < 0 || net_time_before(c->created, tcp_conns[best].created)) best = i;
    }
    return best;
}

int net_tcp_listener_ready(int l) { return !listener_get(l) ? NET_READY_ERR : oldest(l) >= 0 ? NET_READY_IN : 0; }

int net_tcp_accept(int l, uint32_t timeout_ticks) {
    if (!listener_get(l)) return -1;
    uint32_t end = timer_get_ticks() + timeout_ticks;
    for (;;) {
        net_poll();
        if (!listener_get(l)) return -1;
        reap(l);
        uint64_t fl = net_irq_save();
        int best = oldest(l);
        if (best >= 0) tcp_conns[best].listener = -1;
        net_irq_restore(fl);
        if (best >= 0) return best;
        if (timeout_ticks && !net_time_before(timer_get_ticks(), end)) return NET_TCP_ERR_TIMEOUT;
        asm volatile("pause");
    }
}

void net_tcp_unlisten(int l) {
    if (!listener_get(l)) return;
    uint64_t fl = net_irq_save();
    tcp_listeners[l].in_use = 0;
    net_irq_restore(fl);
    for (int i = 0; i < TCP_MAX_CONNS; i++)
        if (tcp_conns[i].in_use && tcp_conns[i].listener == l) tcp_abort(&tcp_conns[i]);
}
