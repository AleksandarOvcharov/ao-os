/* Handing received bytes to the caller and re-opening the window. */
#include "tcp_internal.h"

int net_tcp_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks) {
    tcp_conn_t* c = tcp_get(h);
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
            /* Re-open a (nearly) closed window so the peer doesn't stall: it may wait for room for
             * one segment of its own size, which can be larger than ours (c->mss). */
            if (free_before < TCP_MSS && free_after >= TCP_MSS &&
                (c->state == TCP_ESTABLISHED || c->state == TCP_FIN_WAIT_1 || c->state == TCP_FIN_WAIT_2))
                tcp_send_ack(c);
            return (int)n;
        }
        /* Look at the buffer again: data and FIN may have just arrived. */
        if ((c->fin_received || c->reset || c->state == TCP_CLOSED) && c->rx_count == 0) return -1;
        if (c->rx_count > 0) continue;
        if (!net_time_before(timer_get_ticks(), end)) return 0;
        asm volatile("pause");
    }
}
