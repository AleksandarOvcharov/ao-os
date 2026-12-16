/* DHCP client (RFC 2131): DISCOVER -> OFFER -> REQUEST -> ACK, then lease
 * upkeep.
 *
 * The first lease is taken synchronously by net_dhcp_start(). Afterwards
 * net_tick(), called from the timer interrupt, keeps it alive without ever
 * blocking: BOUND -> (T1) RENEWING, unicast to the server -> (T2) REBINDING,
 * broadcast -> (lease over) the address is dropped and DISCOVER starts again. */
#include "net_internal.h"
#include "string.h"
#include "klog.h"

#define DHCP_SERVER_PORT 67
#define DHCP_CLIENT_PORT 68
#define DHCP_MAGIC 0x63825363u

enum { DHCP_DISCOVER = 1, DHCP_OFFER = 2, DHCP_REQUEST = 3, DHCP_ACK = 5, DHCP_NAK = 6 };

typedef struct {
    uint32_t yiaddr, server, mask, router, dns;
    uint32_t lease, t1, t2;   /* seconds; 0 = not sent */
    uint8_t type;
} dhcp_reply_t;

#define LEASE_INFINITE 0xFFFFFFFFu
#define MIN_RETRY_S    4
#define DISCOVER_S     8

enum lease_state { L_NONE = 0, L_BOUND, L_RENEWING, L_REBINDING, L_SELECTING, L_REQUESTING };

static struct {
    enum lease_state state;
    uint32_t server;
    uint32_t age, lease, t1, t2;   /* seconds */
    uint32_t next_send;            /* age (or wait) at which to (re)transmit */
    uint32_t wait;                 /* seconds spent without a lease */
    uint32_t xid;
    uint32_t offer_ip;
    int sock;                      /* open only while a reply is expected */
    uint32_t ticks;
} ls = { .sock = -1 };

/* Set while net_dhcp_start() runs, so the timer stays out of its way. */
static volatile int manual;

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
    /* With an address already (renew/rebind) name it in ciaddr and take a
     * unicast reply; otherwise ask for a broadcast one. */
    int renewing = type == DHCP_REQUEST && server == 0;
    if (renewing) *(uint32_t*)(b + 12) = net_bswap32(req_ip);
    else *(uint16_t*)(b + 10) = net_bswap16(0x8000);
    memcpy(b + 28, net_status.mac, 6);
    *(uint32_t*)(b + 236) = net_bswap32(DHCP_MAGIC);
    uint8_t* p = b + 240;
    p = put_opt(p, 53, 1, &type);
    uint8_t cid[7] = {1};
    memcpy(cid + 1, net_status.mac, 6);
    p = put_opt(p, 61, 7, cid);
    if (type == DHCP_REQUEST && !renewing) {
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
        else if (code == 51 && l >= 4) out->lease = net_bswap32(*(const uint32_t*)v);
        else if (code == 58 && l >= 4) out->t1 = net_bswap32(*(const uint32_t*)v);
        else if (code == 59 && l >= 4) out->t2 = net_bswap32(*(const uint32_t*)v);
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

static void close_sock(void) {
    if (ls.sock >= 0) udp_unbind(ls.sock);
    ls.sock = -1;
}

static void publish_remaining(void) {
    int leased = ls.state == L_BOUND || ls.state == L_RENEWING || ls.state == L_REBINDING;
    net_cfg.lease_left = !leased ? 0 : ls.lease == LEASE_INFINITE ? LEASE_INFINITE : ls.lease - ls.age;
}

/* Takes over the configuration from an ACK and (re)starts the lease clock. */
static void apply_ack(const dhcp_reply_t* ack, uint32_t server) {
    int moved = !net_cfg.configured || net_cfg.ip != ack->yiaddr;
    net_cfg.ip = ack->yiaddr;
    net_cfg.mask = ack->mask ? ack->mask : 0xFFFFFF00u;
    net_cfg.gateway = ack->router;
    net_cfg.dns = ack->dns ? ack->dns : ack->router;
    net_cfg.dhcp = 1;
    net_cfg.configured = 1;

    ls.server = ack->server ? ack->server : server;
    ls.lease = ack->lease ? ack->lease : LEASE_INFINITE;
    ls.t1 = ack->t1 && ack->t1 < ls.lease ? ack->t1 : ls.lease / 2;
    ls.t2 = ack->t2 && ack->t2 < ls.lease && ack->t2 >= ls.t1 ? ack->t2 : ls.lease - ls.lease / 8;
    ls.age = 0;
    ls.state = L_BOUND;
    close_sock();
    publish_remaining();
    if (moved) arp_send_announce();
}

/* The address is no longer ours: stop using it and look for a new one. */
static void drop_lease(const char* why) {
    klog_warn(why);
    net_cfg.ip = 0;
    net_cfg.configured = 0;
    net_cfg.dhcp = 0;
    close_sock();
    ls.state = L_SELECTING;
    ls.wait = 0;
    ls.next_send = 0;
    publish_remaining();
}

/* Retransmit after half of what is left until the deadline (RFC 2131 4.4.5). */
static uint32_t retry_at(uint32_t deadline) {
    uint32_t half = (deadline - ls.age) / 2;
    return ls.age + (half > MIN_RETRY_S ? half : MIN_RETRY_S);
}

static int open_sock(void) {
    if (ls.sock < 0) ls.sock = udp_bind(DHCP_CLIENT_PORT);
    return ls.sock >= 0;
}

static void send_renew(void) {
    static uint8_t pkt[300];
    if (!open_sock()) return;
    uint16_t n = build(pkt, DHCP_REQUEST, ls.xid, net_cfg.ip, 0);
    if (ls.state == L_RENEWING) {
        /* ip_send() would wait for ARP, which cannot happen in an interrupt:
         * if the next hop is unknown, ask now and send a second later. */
        if (!arp_cached_or_request(ip_next_hop(ls.server))) { ls.next_send = ls.age + 1; return; }
        udp_send_from(DHCP_CLIENT_PORT, ls.server, DHCP_SERVER_PORT, pkt, n);
        ls.next_send = retry_at(ls.t2);
    } else {
        udp_send_broadcast(DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, n);
        ls.next_send = retry_at(ls.lease);
    }
}

static void send_discover(void) {
    static uint8_t pkt[300];
    if (!open_sock()) return;
    ls.xid = net_rand32() | 1u;
    uint16_t n = build(pkt, DHCP_DISCOVER, ls.xid, 0, 0);
    udp_send_broadcast(DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, n);
}

static void lease_second(void) {
    if (ls.state == L_SELECTING || ls.state == L_REQUESTING) {
        if (ls.wait++ >= ls.next_send) {
            ls.state = L_SELECTING;
            ls.next_send = ls.wait - 1 + DISCOVER_S;
            send_discover();
        }
        return;
    }
    if (ls.lease == LEASE_INFINITE) return;

    ls.age++;
    if (ls.age >= ls.lease) { drop_lease("DHCP lease expired"); return; }
    publish_remaining();

    if (ls.state == L_BOUND && ls.age >= ls.t1) {
        ls.state = L_RENEWING;
        ls.xid = net_rand32() | 1u;
        ls.next_send = ls.age;
    }
    if (ls.state == L_RENEWING && ls.age >= ls.t2) {
        ls.state = L_REBINDING;
        ls.next_send = ls.age;
    }
    if (ls.state != L_BOUND && ls.age >= ls.next_send) send_renew();
}

static void lease_receive(void) {
    static uint8_t buf[UDP_DGRAM_MAX];
    dhcp_reply_t r;
    int n = udp_recv(ls.sock, buf, sizeof(buf), 0, 0, 0);
    if (n <= 0 || !parse(buf, (uint16_t)n, ls.xid, &r)) return;

    if (ls.state == L_SELECTING && r.type == DHCP_OFFER) {
        static uint8_t pkt[300];
        ls.server = r.server ? r.server : r.router;
        ls.offer_ip = r.yiaddr;
        uint16_t len = build(pkt, DHCP_REQUEST, ls.xid, ls.offer_ip, ls.server);
        udp_send_broadcast(DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, len);
        ls.state = L_REQUESTING;
    } else if (ls.state != L_SELECTING && r.type == DHCP_ACK) {
        apply_ack(&r, ls.server);
    } else if (ls.state != L_SELECTING && r.type == DHCP_NAK) {
        drop_lease("DHCP server refused the address");
    }
}

/* Timer interrupt, TIMER_HZ times a second. Must never block. */
void net_tick(void) {
    if (manual || ls.state == L_NONE) return;
    if (ls.sock >= 0) lease_receive();
    if (++ls.ticks < TIMER_HZ) return;
    ls.ticks = 0;
    lease_second();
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

        apply_ack(&ack, offer.server);
        ok = 1;
    }
    udp_unbind(sock);

    if (!ok) net_cfg = saved;
    return ok;
}

int net_dhcp_start(void) {
    if (net_status.driver != NET_DRIVER_NE2000) return -1;
    uint64_t fl = net_irq_save();
    manual = 1;
    close_sock();      /* it holds the client port */
    net_irq_restore(fl);
    int ok = acquire();
    manual = 0;
    return ok;
}
