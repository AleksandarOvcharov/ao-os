/* Keeping the lease: dhcp_tick(), called from the timer interrupt, never blocks.
 * BOUND -> (T1) RENEWING -> (T2) REBINDING -> (expiry) drop and DISCOVER again. */
#include "dhcp_internal.h"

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
volatile int manual;

void close_sock(void) {
    if (ls.sock >= 0) udp_unbind(ls.sock);
    ls.sock = -1;
}

static void publish_remaining(void) {
    int leased = ls.state == L_BOUND || ls.state == L_RENEWING || ls.state == L_REBINDING;
    net_cfg.lease_left = !leased ? 0 : ls.lease == LEASE_INFINITE ? LEASE_INFINITE : ls.lease - ls.age;
}

/* Takes over the configuration from an ACK and (re)starts the lease clock. */
void apply_ack(const dhcp_reply_t* ack, uint32_t server) {
    int moved = !net_cfg.configured || net_cfg.ip != ack->yiaddr;
    net_cfg.ip = ack->yiaddr;
    net_cfg.mask = ack->mask ? ack->mask : 0xFFFFFF00u;
    net_cfg.gateway = ack->router;
    net_cfg.dns = ack->dns ? ack->dns : ack->router;
    net_cfg.dhcp = 1;
    net_cfg.guessed = 0;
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

static const char* news;                /* for the user; the screen cannot be had in here */

/* The address is no longer ours: stop using it and look for a new one. */
static void drop_lease(const char* why) {
    news = why;
    net_cfg.ip = 0;
    net_cfg.configured = 0;
    net_cfg.dhcp = 0;
    close_sock();
    ls.state = L_SELECTING;
    ls.wait = 0;
    ls.next_send = 0;
    publish_remaining();
}

void dhcp_stop(void) {
    close_sock();
    ls.state = L_NONE;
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
        net_addr_t server = net_v4(ls.server);
        if (!neigh_cached_or_request(net_next_hop(server))) { ls.next_send = ls.age + 1; return; }
        udp_send_from(DHCP_CLIENT_PORT, server, DHCP_SERVER_PORT, pkt, n);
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
const char* dhcp_tick(void) {
    news = 0;
    if (manual || ls.state == L_NONE) return 0;
    if (ls.sock >= 0) lease_receive();
    if (++ls.ticks < TIMER_HZ) return news;
    ls.ticks = 0;
    lease_second();
    return news;
}
