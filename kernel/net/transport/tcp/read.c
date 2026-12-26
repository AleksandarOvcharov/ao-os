/* Handing received bytes to the caller and re-opening the window. */
#include "tcp_internal.h"

int net_tcp_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks) {
    tcp_conn_t* c = tcp_get(h);
    if (!c || !buf || max == 0) return -1;
    uint32_t end = timer_get_ticks() + timeout_ticks;
    for (;;) {
        if (c->rx_count == 0) net_poll();
        if (c->rx_count == 0 && !c->fin_received && !c->reset && c->state != TCP_CLOSED) {
            if (!net_time_before(timer_get_ticks(), end)) return 0;
            for (int i = 0; i < 50; i++) asm volatile("pause");     /* the lock is for those who have something to do */
            continue;
        }
        uint64_t fl = net_lock();
        uint32_t free_before = TCP_RX_SIZE - c->rx_count, n = 0;
        while (n < max && c->rx_count > 0) {
            uint32_t piece = c->rx_count < max - n ? c->rx_count : max - n;
            if (piece > TCP_RX_SIZE - c->rx_tail) piece = TCP_RX_SIZE - c->rx_tail;
            memcpy((uint8_t*)buf + n, c->rx + c->rx_tail, piece);
            c->rx_tail = (c->rx_tail + piece) % TCP_RX_SIZE;
            c->rx_count -= piece;
            n += piece;
        }
        /* Re-open a (nearly) closed window so the peer doesn't stall: it may wait for room for
         * one segment of its own size, which can be larger than ours (c->mss). */
        if (free_before < TCP_MSS && TCP_RX_SIZE - c->rx_count >= TCP_MSS &&
            (c->state == TCP_ESTABLISHED || c->state == TCP_FIN_WAIT_1 || c->state == TCP_FIN_WAIT_2))
            tcp_send_ack(c);
        int over = c->fin_received || c->reset || c->state == TCP_CLOSED;
        net_unlock(fl);
        if (n) return (int)n;
        if (over) return -1;
    }
}
