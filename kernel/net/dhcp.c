/* DHCP client (RFC 2131): DISCOVER -> OFFER -> REQUEST -> ACK. */
#include "net_internal.h"
#include "string.h"
#include "klog.h"

#define DHCP_SERVER_PORT 67
#define DHCP_CLIENT_PORT 68
#define DHCP_MAGIC 0x63825363u

enum { DHCP_DISCOVER = 1, DHCP_OFFER = 2, DHCP_REQUEST = 3, DHCP_ACK = 5, DHCP_NAK = 6 };

typedef struct {
    uint32_t yiaddr, server, mask, router, dns;
    uint8_t type;
} dhcp_reply_t;

static uint8_t* put_opt(uint8_t* p, uint8_t code, uint8_t len, const void* v) {
    *p++ = code;
    *p++ = len;
    memcpy(p, v, len);
    return p + len;
}

static uint16_t build(uint8_t* b, uint8_t type, uint32_t xid, uint32_t req_ip, uint32_t server) {
    memset(b, 0, 300);
    b[0] = 1; b[1] = 1; b[2] = 6;                       /* BOOTREQUEST, ethernet, hlen 6 */
    *(uint32_t*)(b + 4) = net_bswap32(xid);
    *(uint16_t*)(b + 10) = net_bswap16(0x8000);         /* ask for a broadcast reply */
    memcpy(b + 28, net_status.mac, 6);
    *(uint32_t*)(b + 236) = net_bswap32(DHCP_MAGIC);
    uint8_t* p = b + 240;
    p = put_opt(p, 53, 1, &type);
    uint8_t cid[7] = {1};
    memcpy(cid + 1, net_status.mac, 6);
    p = put_opt(p, 61, 7, cid);
    if (type == DHCP_REQUEST) {
        uint32_t r = net_bswap32(req_ip), s = net_bswap32(server);
        p = put_opt(p, 50, 4, &r);
        p = put_opt(p, 54, 4, &s);
    }
    static const uint8_t params[] = {1, 3, 6};          /* mask, router, dns */
    p = put_opt(p, 55, sizeof(params), params);
    *p++ = 255;
    return 300;
}

static int parse(const uint8_t* b, uint16_t len, uint32_t xid, dhcp_reply_t* out) {
    if (len < 241 || b[0] != 2) return 0;
    if (net_bswap32(*(const uint32_t*)(b + 4)) != xid) return 0;
    for (int k = 0; k < 6; k++) if (b[28 + k] != net_status.mac[k]) return 0;
    if (net_bswap32(*(const uint32_t*)(b + 236)) != DHCP_MAGIC) return 0;
    memset(out, 0, sizeof(*out));
    out->yiaddr = net_bswap32(*(const uint32_t*)(b + 16));
    uint16_t i = 240;
    while (i < len) {
        uint8_t code = b[i++];
        if (code == 255) break;
        if (code == 0) continue;
        if (i >= len) break;
        uint8_t l = b[i++];
        if (i + l > len) break;
        const uint8_t* v = b + i;
        if (code == 53 && l >= 1) out->type = v[0];
        else if (code == 1 && l >= 4) out->mask = net_bswap32(*(const uint32_t*)v);
        else if (code == 3 && l >= 4) out->router = net_bswap32(*(const uint32_t*)v);
        else if (code == 6 && l >= 4) out->dns = net_bswap32(*(const uint32_t*)v);
        else if (code == 54 && l >= 4) out->server = net_bswap32(*(const uint32_t*)v);
        i = (uint16_t)(i + l);
    }
    return out->type != 0;
}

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

int net_dhcp_start(void) {
    if (net_status.driver != NET_DRIVER_NE2000) return -1;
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

        net_cfg.ip = ack.yiaddr;
        net_cfg.mask = ack.mask ? ack.mask : 0xFFFFFF00u;
        net_cfg.gateway = ack.router;
        net_cfg.dns = ack.dns ? ack.dns : ack.router;
        net_cfg.dhcp = 1;
        net_cfg.configured = 1;
        ok = 1;
    }
    udp_unbind(sock);

    if (!ok) {
        net_cfg = saved;
        return 0;
    }
    arp_send_announce();
    return 1;
}
