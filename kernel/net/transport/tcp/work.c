/* What a connection does while nobody waits for it: connecting, sending what is queued, closing.
 * An answer from the peer moves it on (input.c), or else the timer. */
#include "tcp_internal.h"

#define ASK_TICKS   50           /* between questions for the address of the next hop */
#define LAST_TICKS  200          /* closing ends after this, whatever the peer does */

void tcp_fail(tcp_conn_t* c, int error) {
    c->error = error;
    c->reset = 1;
    c->state = TCP_CLOSED;
    c->connecting = c->queued = 0;
}

/* Is the address of the next hop known? Sending would wait for it. */
static int reachable(tcp_conn_t* c) {
    net_addr_t hop = net_next_hop(c->remote);
    if (neigh_cached(hop)) { c->asked = 0; return 1; }
    if (c->asked && net_time_before(timer_get_ticks(), c->ask_next)) return 0;
    neigh_cached_or_request(hop);
    if (++c->asked > (c->connecting ? 3 : 20)) tcp_fail(c, NET_TCP_ERR_ROUTE);
    c->ask_next = timer_get_ticks() + ASK_TICKS;
    return 0;
}

static void connect_step(tcp_conn_t* c) {
    if (c->state != TCP_SYN_SENT) { c->connecting = 0; return; }
    if (net_time_before(timer_get_ticks(), c->next)) return;
    if (c->tries == c->max_tries) { tcp_fail(c, NET_TCP_ERR_TIMEOUT); return; }
    if (!reachable(c)) return;
    c->next = timer_get_ticks() + (100u << c->tries++);        /* 1s, 2s, 4s, 8s */
    if (tcp_send_seg(c, TCP_FLAG_SYN, c->iss, 0, 0) < 0) tcp_fail(c, NET_TCP_ERR_NO_NIC);
}

static void close_step(tcp_conn_t* c) {
    uint32_t now = timer_get_ticks();
    if (c->state == TCP_ESTABLISHED || c->state == TCP_CLOSE_WAIT) {
        if (!reachable(c)) return;
        c->state = c->state == TCP_ESTABLISHED ? TCP_FIN_WAIT_1 : TCP_LAST_ACK;
        c->next = now + LAST_TICKS / 2;
        c->give_up = now + LAST_TICKS;
        c->snd_max = ++c->snd_nxt;
        tcp_send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, c->snd_nxt - 1, 0, 0);
    } else if (c->state < TCP_ESTABLISHED || c->state == TCP_CLOSED || !net_time_before(now, c->give_up)) {
        tcp_free(c);
    /* In FIN_WAIT_2 it only waits for the peer's FIN: freeing it now would answer
     * that with a RST, which can discard what we sent. */
    } else if (c->state != TCP_FIN_WAIT_2 && !net_time_before(now, c->next) && reachable(c)) {
        c->next = c->give_up;
        tcp_send_seg(c, TCP_FLAG_FIN | TCP_FLAG_ACK, c->snd_nxt - 1, 0, 0);
    }
}

void tcp_work(tcp_conn_t* c) {
    if (!c->in_use) return;
    if (c->connecting) connect_step(c);
    if (c->queued && reachable(c)) {
        int going = tcp_send_step(c, &c->send);
        if (going <= 0) { c->snd_nxt = c->snd_max; c->queued = 0; }
        if (going < 0) tcp_fail(c, NET_TCP_ERR_TIMEOUT);
    }
    if (c->closing && !c->queued) close_step(c);
}

/* Timer interrupt. */
void tcp_tick(void) {
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        tcp_conn_t* c = &tcp_conns[i];
        if (!c->in_use || !(c->connecting || c->queued || c->closing)) continue;
        net_poll();                              /* not every card announces what it receives */
        tcp_work(c);
    }
}

/* Takes what there is room for. */
int net_tcp_queue(int h, const void* data, uint32_t len) {
    tcp_conn_t* c = tcp_get(h);
    if (!c) return -1;
    uint64_t fl = net_irq_save();
    int n = -1;
    if (c->state == TCP_SYN_SENT) n = 0;
    else if (c->state == TCP_ESTABLISHED || c->state == TCP_CLOSE_WAIT) {
        tcp_sender_t* s = &c->send;
        if (c->queued) {                         /* what has arrived makes room */
            uint32_t gone = s->acked - s->base, left = s->end - s->acked;
            for (uint32_t i = 0; gone && i < left; i++) c->tx[i] = c->tx[gone + i];
            s->base = s->acked;
        } else {
            tcp_send_begin(c, s, c->tx, 0);
            c->dup_acks = 0;
        }
        uint32_t used = s->end - s->base, room = TCP_TX_SIZE - used;
        n = (int)(len < room ? len : room);
        memcpy(c->tx + used, data, (size_t)n);
        s->end += (uint32_t)n;
        c->queued = s->end != s->base;
        tcp_work(c);
    }
    net_irq_restore(fl);
    return n;
}

int net_tcp_ready(int h) {
    const tcp_conn_t* c = tcp_get(h);
    if (!c) return NET_READY_ERR;
    int ready = 0;
    if (c->rx_count || c->fin_received || c->state == TCP_CLOSED) ready |= NET_READY_IN;
    if (c->state == TCP_CLOSED) ready |= NET_READY_ERR;
    /* Not for every byte that fits: the program would be woken for each. */
    if ((c->state == TCP_ESTABLISHED || c->state == TCP_CLOSE_WAIT) &&
        (!c->queued || c->send.end - c->snd_una <= TCP_TX_SIZE / 2)) ready |= NET_READY_OUT;
    return ready;
}
