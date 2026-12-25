/* ICMP: answer echo requests, send echo requests (ping). */
#include "net_internal.h"
#include "string.h"

static uint16_t seq_counter;
static net_addr_t pending_ip;
static volatile uint16_t pending_seq;
static volatile int pending_done;
static uint8_t reply_buf[1480];   /* only used from the RX loop (non-reentrant) */

void icmp_input(const uint8_t* ip, uint8_t ihl, uint16_t total) {
    const uint8_t* icmp = ip + ihl;
    uint16_t icmp_len = (uint16_t)(total - ihl);
    if (icmp_len < 8) { net_status.dropped++; return; }
    if (net_csum(icmp, icmp_len) != 0) { net_status.checksum_errors++; return; }

    uint32_t src = net_bswap32(*(const uint32_t*)(ip + 12));
    if (icmp[0] == 8 && net_cfg.configured) {            /* echo request */
        if (icmp_len > sizeof(reply_buf) || !fw_in(FW_PING, net_v4(src), 0)) return;
        memcpy(reply_buf, icmp, icmp_len);
        reply_buf[0] = 0;
        reply_buf[2] = reply_buf[3] = 0;
        *(uint16_t*)(reply_buf + 2) = net_csum(reply_buf, icmp_len);
        ip_send(src, IP_PROTO_ICMP, reply_buf, icmp_len);
    } else if (icmp[0] == 0) {                            /* echo reply */
        icmp_answered(net_v4(src), net_read16(icmp + 6));
    }
}

void icmp_answered(net_addr_t from, uint16_t seq) {
    if (!net_addr_eq(from, pending_ip) || seq != pending_seq) return;
    pending_done = 1;
    net_status.last_ping_ok = 1;
}

int net_ping_rtt(net_addr_t ip, uint32_t* rtt_ms) {
    if (net_status.driver == NET_DRIVER_NONE) return -1;
    net_addr_t src;
    if (!net_source(ip, &src) || !fw_out(FW_PING, ip, 0)) return 0;
    int v4 = net_is_v4(ip);
    uint8_t pkt[8 + 32];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = v4 ? 8 : 128;                       /* echo request */
    *(uint16_t*)(pkt + 4) = net_bswap16(0xA0);
    uint16_t seq = ++seq_counter;
    *(uint16_t*)(pkt + 6) = net_bswap16(seq);
    for (int i = 0; i < 32; i++) pkt[8 + i] = (uint8_t)('a' + (i % 26));
    *(uint16_t*)(pkt + 2) = v4 ? net_csum(pkt, sizeof(pkt)) : net_l4_csum(src, ip, IP_PROTO_ICMPV6, pkt, sizeof(pkt));

    pending_ip = ip;
    pending_seq = seq;
    pending_done = 0;
    net_status.last_ping_ok = 0;
    net_status.last_ping_seq = seq;

    uint32_t start = timer_get_ticks();
    int r = net_transmit(src, ip, v4 ? IP_PROTO_ICMP : IP_PROTO_ICMPV6, pkt, sizeof(pkt));
    if (r == -1) return -1;
    if (r != 0) return 0;

    uint32_t end = timer_get_ticks() + 300;   /* 3 s */
    while (net_time_before(timer_get_ticks(), end)) {
        net_poll();
        if (pending_done) {
            if (rtt_ms) *rtt_ms = (timer_get_ticks() - start) * (1000 / TIMER_HZ);
            return 1;
        }
        asm volatile("pause");
    }
    return 0;
}

