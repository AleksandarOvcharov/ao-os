/* DHCP client (RFC 2131): the synchronous DISCOVER -> OFFER -> REQUEST -> ACK
 * that takes the first lease. */
#include "dhcp_internal.h"

/* Waits for a reply of the wanted type (or a NAK). */
static int wait_reply(int sock, uint32_t xid, uint8_t want, dhcp_reply_t* out, uint32_t ticks) {
    uint8_t buf[UDP_DGRAM_MAX];
    uint32_t end = timer_get_ticks() + ticks;
    while (net_time_before(timer_get_ticks(), end)) {
        uint32_t left = end - timer_get_ticks();
        int n = udp_recv(sock, buf, sizeof(buf), 0, 0, left > 20 ? 20 : left);
        if (n > 0 && parse(buf, (uint16_t)n, xid, out)) {
            if (out->type == want) return 1;
            if (out->type == DHCP_NAK) return -1;
        }
    }
    return 0;
}

static int acquire(void) {
    int sock = udp_bind(DHCP_CLIENT_PORT);
    if (sock < 0) return 0;

    net_config_t saved = net_cfg;
    int ok = 0;
    /* Until we own an address the RX path must accept frames for any IP. */
    net_cfg.configured = 0;
    net_cfg.ip = 0;

    uint8_t pkt[300];
    for (int attempt = 0; attempt < 3 && !ok; attempt++) {
        uint32_t xid = net_rand32() | 1u;
        uint16_t n = build(pkt, DHCP_DISCOVER, xid, 0, 0);
        if (udp_send_broadcast(DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, n) != 0) break;

        dhcp_reply_t offer;
        if (wait_reply(sock, xid, DHCP_OFFER, &offer, 100) != 1) continue;
        if (offer.server == 0) offer.server = offer.router;

        n = build(pkt, DHCP_REQUEST, xid, offer.yiaddr, offer.server);
        if (udp_send_broadcast(DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, n) != 0) break;

        dhcp_reply_t ack;
        if (wait_reply(sock, xid, DHCP_ACK, &ack, 100) != 1) continue;

        uint64_t fl = net_lock();
        apply_ack(&ack, offer.server);
        net_unlock(fl);
        ok = 1;
    }
    udp_unbind(sock);

    if (!ok) net_cfg = saved;
    return ok;
}

int net_dhcp_start(void) {
    if (net_status.driver == NET_DRIVER_NONE) return -1;
    uint64_t fl = net_lock();
    manual = 1;
    close_sock();      /* it holds the client port */
    net_unlock(fl);
    int ok = acquire();
    manual = 0;
    return ok;
}
