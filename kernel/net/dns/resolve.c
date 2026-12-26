/* DNS stub resolver: A and AAAA records over UDP, small cache. */
#include "dns_internal.h"
#include "netconfig.h"

#define DNS_PORT_BASE 40000
#define DNS_CACHE     8
#define DNS_NAME_MAX  128
#define SECOND_WAIT   30        /* 0.3 s: some servers never answer one of the two questions */

typedef struct {
    char name[DNS_NAME_MAX];
    net_host_t host;
    uint32_t expires;
    int valid;
} dns_cache_t;

typedef struct {
    uint16_t type, id;
    int done;                   /* answered, or not asked */
    int found;
    net_addr_t ip;
} question_t;

static dns_cache_t cache[DNS_CACHE];
static int cache_next;

static int name_eq(const char* a, const char* b) {
    for (; *a || *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}

/* The one that the user set. Else the IPv4 server unless it is only guessed and a router named one. */
static int server(net_addr_t* out) {
    if (net_dns_fixed(out)) return 1;
    if (net_cfg6.dns_left && !(net_cfg.configured && !net_cfg.guessed && net_cfg.dns)) *out = net_cfg6.dns;
    else *out = net_v4(net_cfg.dns);
    return net_cfg6.dns_left || net_cfg.dns;
}

/* IPv6 goes first if we have an address of the whole Internet; a private one may lead nowhere (RFC 6724). */
static int prefer_ipv6(net_addr_t to) {
    net_addr_t src;
    return ip6_source(to, &src) && (src.b[0] & 0xE0) == 0x20;
}

static void ask(int sock, uint16_t sport, net_addr_t to, const char* name, question_t q[2], uint32_t* ttl) {
    uint8_t packet[DNS_QUERY_MAX], resp[UDP_DGRAM_MAX];
    for (int attempt = 0; attempt < 3 && !(q[0].done && q[1].done); attempt++) {
        for (int i = 0; i < 2; i++) {
            if (q[i].done) continue;
            int n = build_query(packet, q[i].id, name, q[i].type);
            if (n < 0) return;
            udp_send_from(sport, to, 53, packet, (uint16_t)n);
        }
        uint32_t end = timer_get_ticks() + 200;       /* 2 s per attempt */
        while (!(q[0].done && q[1].done) && net_time_before(timer_get_ticks(), end)) {
            net_addr_t from;
            uint16_t from_port = 0;
            int n = udp_recv(sock, resp, sizeof(resp), &from, &from_port, 5);
            if (n <= 0 || !net_addr_eq(from, to) || from_port != 53) continue;   /* not from our resolver */
            for (int i = 0; i < 2; i++) {
                uint32_t t = 0;
                int r = q[i].done ? -1 : parse_response(resp, n, q[i].id, q[i].type, &q[i].ip, &t);
                if (r < 0) continue;
                q[i].done = 1;
                q[i].found = r;
                if (r && t < *ttl) *ttl = t;
                if (r && !net_time_before(end, timer_get_ticks() + SECOND_WAIT)) end = timer_get_ticks() + SECOND_WAIT;
            }
        }
        if (q[0].found || q[1].found) return;
    }
}

void net_dns_forget(void) {
    uint64_t fl = net_lock();
    for (int i = 0; i < DNS_CACHE; i++) cache[i].valid = 0;
    net_unlock(fl);
}

int net_dns_resolve(const char* name, net_host_t* out) { return net_dns_resolve_for(name, out, 0); }

int net_dns_resolve_for(const char* name, net_host_t* out, uint64_t owner) {
    if (!name || !*name || !out) return 0;
    if (net_status.driver == NET_DRIVER_NONE) return -1;

    out->n = 1;
    if (net_parse_addr(name, &out->a[0])) return 1;

    if (strlen(name) >= DNS_NAME_MAX) return 0;
    uint32_t now = timer_get_ticks();
    uint64_t fl = net_lock();
    int known = 0;
    for (int i = 0; i < DNS_CACHE && !known; i++) {
        known = cache[i].valid && net_time_before(now, cache[i].expires) && name_eq(cache[i].name, name);
        if (known) *out = cache[i].host;
    }
    net_addr_t to;
    int there = server(&to);
    net_unlock(fl);
    if (known || !there) return known;

    uint16_t sport = (uint16_t)(DNS_PORT_BASE + (net_rand32() % 12000));
    int sock = udp_bind(sport);
    if (sock < 0) return 0;
    udp_set_owner(sock, owner);

    question_t q[2] = {{ .type = DNS_AAAA, .id = (uint16_t)net_rand32(), .done = 1 }, { .type = DNS_A, .id = (uint16_t)net_rand32() }};
    for (int i = 1; i < NET6_ADDRS; i++) if (net_cfg6.addr[i].state == NET6_READY) q[0].done = 0;
    uint32_t ttl = 300;
    ask(sock, sport, to, name, q, &ttl);
    udp_unbind(sock);

    out->n = 0;
    int first = q[0].found && prefer_ipv6(q[0].ip) ? 0 : 1;
    if (q[first].found) out->a[out->n++] = q[first].ip;
    if (q[!first].found) out->a[out->n++] = q[!first].ip;
    if (!out->n) return 0;

    fl = net_lock();
    dns_cache_t* c = &cache[cache_next++ % DNS_CACHE];
    strcpy(c->name, name);
    c->host = *out;
    c->expires = timer_get_ticks() + (ttl < 10 ? 10 : ttl) * TIMER_HZ;
    c->valid = 1;
    net_unlock(fl);
    return 1;
}
