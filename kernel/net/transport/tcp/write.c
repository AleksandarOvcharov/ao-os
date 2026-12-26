/* Sending with a sliding window.
 *
 * Several segments are kept in flight, up to the smaller of the peer's window
 * and a congestion window (slow start, then congestion avoidance). Three
 * duplicate ACKs resend the missing segment at once; a timeout falls back to
 * one segment and resends from the oldest unacknowledged byte. */
#include "tcp_internal.h"

#define RTO_TICKS      100   /* first retransmission timeout: 1 s */
#define RTO_MAX_TICKS  800
#define MAX_TIMEOUTS   7
#define CWND_MAX       65535u

static uint32_t umin(uint32_t a, uint32_t b) { return a < b ? a : b; }
static uint32_t umax(uint32_t a, uint32_t b) { return a > b ? a : b; }

void tcp_send_begin(const tcp_conn_t* c, tcp_sender_t* s, const uint8_t* bytes, uint32_t len) {
    /* What follows at once need not start slowly again: RFC 5681 4.1. */
    int known = c->cwnd && timer_get_ticks() - c->sent < RTO_TICKS;
    *s = (tcp_sender_t){ .bytes = bytes, .base = c->snd_nxt, .end = c->snd_nxt + len, .acked = c->snd_nxt, .recover = c->snd_nxt,
                         .cwnd = known ? umax(c->cwnd, 3u * c->mss) : 3u * c->mss, .ssthresh = known ? c->ssthresh : CWND_MAX, .rto = RTO_TICKS, .deadline = timer_get_ticks() + RTO_TICKS };
}

int tcp_send_step(tcp_conn_t* c, tcp_sender_t* s) {
    const uint32_t mss = c->mss;
    if (c->reset || c->state == TCP_CLOSED) return -1;

    uint32_t una = c->snd_una;
    if (una != s->acked) {
        uint32_t n = una - s->acked;
        s->cwnd += s->cwnd < s->ssthresh ? umin(n, mss) : umax(mss * mss / s->cwnd, 1);
        s->cwnd = umin(s->cwnd, CWND_MAX);
        s->acked = una;
        s->timeouts = 0;
        s->rto = RTO_TICKS;
        s->deadline = timer_get_ticks() + s->rto;
    }
    if (!seq_lt(s->acked, s->end)) {
        c->cwnd = s->cwnd; c->ssthresh = s->ssthresh; c->sent = timer_get_ticks();
        return 0;
    }
    if (seq_lt(c->snd_nxt, una)) c->snd_nxt = una;

    if (c->dup_acks >= 3 && seq_le(s->recover, una)) {        /* fast retransmit */
        s->ssthresh = umax((c->snd_max - una) / 2, 2 * mss);
        s->cwnd = s->ssthresh;
        s->recover = c->snd_max;
        c->dup_acks = 0;
        tcp_send_seg(c, TCP_FLAG_ACK | TCP_FLAG_PSH, una, s->bytes + (una - s->base), (uint16_t)umin(mss, s->end - una));
    }

    uint32_t window = umin(c->snd_wnd, s->cwnd);
    while (seq_lt(c->snd_nxt, s->end)) {
        uint32_t flight = c->snd_nxt - una;
        if (flight >= window) break;
        uint32_t left = s->end - c->snd_nxt;
        uint32_t n = umin(umin(mss, left), window - flight);
        if (n < mss && n < left && flight) break;              /* no silly little segments */
        uint32_t seq = c->snd_nxt;
        /* Count it as sent before it leaves: the ACK may arrive inside the call. */
        c->snd_nxt = seq + n;
        if (seq_lt(c->snd_max, c->snd_nxt)) c->snd_max = c->snd_nxt;
        if (tcp_send_seg(c, TCP_FLAG_ACK | TCP_FLAG_PSH, seq, s->bytes + (seq - s->base), (uint16_t)n) < 0) {
            c->snd_nxt = seq;                                  /* the card is busy: again at the next step, until the time below is over */
            break;
        }
    }

    if (!net_time_before(timer_get_ticks(), s->deadline)) {
        if (++s->timeouts >= MAX_TIMEOUTS) return -1;
        if (c->snd_wnd == 0) {                                 /* zero-window probe */
            if (seq_lt(c->snd_max, una + 1)) c->snd_max = una + 1;
            tcp_send_seg(c, TCP_FLAG_ACK, una, s->bytes + (una - s->base), 1);
        } else {
            s->ssthresh = umax((c->snd_max - una) / 2, 2 * mss);
            s->cwnd = mss;
            c->snd_nxt = una;                                  /* go back */
            s->recover = c->snd_max;
        }
        c->dup_acks = 0;
        s->rto = umin(s->rto * 2, RTO_MAX_TICKS);
        s->deadline = timer_get_ticks() + s->rto;
    }
    return 1;
}

int net_tcp_write(int h, const void* data, uint32_t len) {
    tcp_conn_t* c = tcp_get(h);
    if (!c || !data || len == 0) return -1;
    tcp_sender_t s;
    int going;
    uint64_t fl = net_lock();
    while (c->queued || c->writing) {                          /* that goes first */
        tcp_work(c);
        net_unlock(fl);
        net_poll();
        asm volatile("pause");
        fl = net_lock();
    }
    if (c->state != TCP_ESTABLISHED && c->state != TCP_CLOSE_WAIT) { net_unlock(fl); return -1; }
    c->writing = 1;
    tcp_send_begin(c, &s, data, len);
    c->dup_acks = 0;
    do {
        net_unlock(fl);
        net_poll();
        asm volatile("pause");
        fl = net_lock();
        going = c->reset || tcp_reachable(c) ? tcp_send_step(c, &s) : 1;
    } while (going > 0);

    c->snd_nxt = c->snd_max;
    c->writing = 0;
    /* What did not arrive is gone with `data`, so nothing can follow it. */
    if (going < 0) tcp_fail(c, NET_TCP_ERR_TIMEOUT);
    net_unlock(fl);
    uint32_t done = umin(s.acked - s.base, len);
    return going < 0 && done == 0 ? -1 : (int)done;
}
