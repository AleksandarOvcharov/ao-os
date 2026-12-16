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

int net_tcp_write(int h, const void* data, uint32_t len) {
    tcp_conn_t* c = tcp_get(h);
    if (!c || !data || len == 0) return -1;
    if (c->state != TCP_ESTABLISHED && c->state != TCP_CLOSE_WAIT) return -1;

    const uint8_t* bytes = (const uint8_t*)data;
    const uint32_t base = c->snd_nxt, end = base + len;
    const uint32_t mss = c->mss;
    uint32_t cwnd = 3 * mss, ssthresh = CWND_MAX;
    uint32_t acked = base;          /* snd_una as last seen here */
    uint32_t recover = base;        /* no second fast retransmit before this */
    uint32_t rto = RTO_TICKS, deadline = timer_get_ticks() + rto;
    int timeouts = 0, failed = 0;
    c->dup_acks = 0;

    while (seq_lt(acked, end)) {
        net_poll();
        if (c->reset || c->state == TCP_CLOSED) { failed = 1; break; }

        uint32_t una = c->snd_una;
        if (una != acked) {
            uint32_t n = una - acked;
            cwnd += cwnd < ssthresh ? umin(n, mss) : umax(mss * mss / cwnd, 1);
            cwnd = umin(cwnd, CWND_MAX);
            acked = una;
            timeouts = 0;
            rto = RTO_TICKS;
            deadline = timer_get_ticks() + rto;
            if (!seq_lt(acked, end)) break;
        }
        if (seq_lt(c->snd_nxt, una)) c->snd_nxt = una;

        if (c->dup_acks >= 3 && seq_le(recover, una)) {       /* fast retransmit */
            ssthresh = umax((c->snd_max - una) / 2, 2 * mss);
            cwnd = ssthresh;
            recover = c->snd_max;
            c->dup_acks = 0;
            tcp_send_seg(c, TCP_FLAG_ACK | TCP_FLAG_PSH, una, bytes + (una - base),
                         (uint16_t)umin(mss, end - una));
        }

        uint32_t window = umin(c->snd_wnd, cwnd);
        while (seq_lt(c->snd_nxt, end)) {
            uint32_t flight = c->snd_nxt - una;
            if (flight >= window) break;
            uint32_t left = end - c->snd_nxt;
            uint32_t n = umin(umin(mss, left), window - flight);
            if (n < mss && n < left && flight) break;          /* no silly little segments */
            uint32_t seq = c->snd_nxt;
            /* Count it as sent before it leaves: the ACK may arrive inside the call. */
            c->snd_nxt = seq + n;
            if (seq_lt(c->snd_max, c->snd_nxt)) c->snd_max = c->snd_nxt;
            if (tcp_send_seg(c, TCP_FLAG_ACK | TCP_FLAG_PSH, seq, bytes + (seq - base), (uint16_t)n) < 0) {
                failed = 1;
                break;
            }
        }
        if (failed) break;

        if (!net_time_before(timer_get_ticks(), deadline)) {
            if (++timeouts >= MAX_TIMEOUTS) { failed = 1; break; }
            una = c->snd_una;
            if (c->snd_wnd == 0) {                             /* zero-window probe */
                if (seq_lt(c->snd_max, una + 1)) c->snd_max = una + 1;
                tcp_send_seg(c, TCP_FLAG_ACK, una, bytes + (una - base), 1);
            } else {
                ssthresh = umax((c->snd_max - una) / 2, 2 * mss);
                cwnd = mss;
                c->snd_nxt = una;                              /* go back */
                recover = c->snd_max;
            }
            c->dup_acks = 0;
            rto = umin(rto * 2, RTO_MAX_TICKS);
            deadline = timer_get_ticks() + rto;
        }
        asm volatile("pause");
    }

    c->snd_nxt = c->snd_max;
    uint32_t done = umin(acked - base, len);
    if (failed && done == 0) return -1;
    return (int)done;
}
