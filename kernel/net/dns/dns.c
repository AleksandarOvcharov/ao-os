/* DNS stub resolver: A records over UDP, small cache, CNAME-tolerant. */
#include "net_internal.h"
#include "string.h"

#define DNS_PORT_BASE 40000
#define DNS_CACHE     8
#define DNS_NAME_MAX  128

typedef struct {
    char name[DNS_NAME_MAX];
    uint32_t ip;
    uint32_t expires;
    int valid;
} dns_cache_t;

static dns_cache_t cache[DNS_CACHE];
static int cache_next;

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int name_eq(const char* a, const char* b) {
    while (*a && *b) { if (lower(*a) != lower(*b)) return 0; a++; b++; }
    return *a == *b;
}

/* Encode "a.b.c" as length-prefixed labels. Returns bytes written or -1. */
static int encode_name(const char* name, uint8_t* out, int max) {
    int pos = 0;
    while (*name) {
        const char* dot = name;
        while (*dot && *dot != '.') dot++;
        int l = (int)(dot - name);
        if (l == 0 || l > 63 || pos + l + 2 > max) return -1;
        out[pos++] = (uint8_t)l;
        for (int i = 0; i < l; i++) out[pos++] = (uint8_t)lower(name[i]);
        name = *dot ? dot + 1 : dot;
    }
    if (pos == 0 || pos + 1 > max) return -1;
    out[pos++] = 0;
    return pos;
}

/* Skips an encoded name (with compression pointers) starting at *p. */
static int skip_name(const uint8_t* b, int len, int p) {
    while (p < len) {
        uint8_t c = b[p];
        if (c == 0) return p + 1;
        if ((c & 0xC0) == 0xC0) return p + 2 <= len ? p + 2 : -1;
        if (c & 0xC0) return -1;
        p += 1 + c;
    }
    return -1;
}

static int parse_response(const uint8_t* b, int len, uint16_t id, uint32_t* ip, uint32_t* ttl) {
    if (len < 12) return -1;
    if (net_bswap16(*(const uint16_t*)b) != id) return -1;
    uint16_t flags = net_bswap16(*(const uint16_t*)(b + 2));
    if (!(flags & 0x8000)) return -1;                 /* not a response */
    if ((flags & 0x000F) != 0) return 0;              /* NXDOMAIN, SERVFAIL, ... */
    uint16_t qd = net_bswap16(*(const uint16_t*)(b + 4));
    uint16_t an = net_bswap16(*(const uint16_t*)(b + 6));
    int p = 12;
    for (int i = 0; i < qd; i++) {
        p = skip_name(b, len, p);
        if (p < 0 || p + 4 > len) return -1;
        p += 4;
    }
    for (int i = 0; i < an; i++) {
        p = skip_name(b, len, p);
        if (p < 0 || p + 10 > len) return -1;
        uint16_t type = net_bswap16(*(const uint16_t*)(b + p));
        uint16_t cls  = net_bswap16(*(const uint16_t*)(b + p + 2));
        uint32_t t    = net_bswap32(*(const uint32_t*)(b + p + 4));
        uint16_t rdl  = net_bswap16(*(const uint16_t*)(b + p + 8));
        p += 10;
        if (p + rdl > len) return -1;
        if (type == 1 && cls == 1 && rdl == 4) {
            *ip = net_bswap32(*(const uint32_t*)(b + p));
            *ttl = t;
            return 1;
        }
        p += rdl;                                      /* CNAME etc: keep scanning */
    }
    return 0;
}

int net_dns_resolve(const char* name, uint32_t* out_ip) { return net_dns_resolve_for(name, out_ip, 0); }

int net_dns_resolve_for(const char* name, uint32_t* out_ip, uint64_t owner) {
    if (!name || !*name || !out_ip) return 0;
    if (net_status.driver == NET_DRIVER_NONE) return -1;

    uint32_t lit = net_parse_ipv4(name);
    if (lit) { *out_ip = lit; return 1; }

    if (strlen(name) >= DNS_NAME_MAX) return 0;
    uint32_t now = timer_get_ticks();
    for (int i = 0; i < DNS_CACHE; i++) {
        if (cache[i].valid && net_time_before(now, cache[i].expires) && name_eq(cache[i].name, name)) {
            *out_ip = cache[i].ip;
            return 1;
        }
    }
    if (!net_cfg.dns) return 0;

    uint8_t q[12 + 256 + 4];
    memset(q, 0, 12);
    uint16_t id = (uint16_t)net_rand32();
    *(uint16_t*)q = net_bswap16(id);
    *(uint16_t*)(q + 2) = net_bswap16(0x0100);        /* recursion desired */
    *(uint16_t*)(q + 4) = net_bswap16(1);
    int nl = encode_name(name, q + 12, 256);
    if (nl < 0) return 0;
    int qlen = 12 + nl;
    *(uint16_t*)(q + qlen) = net_bswap16(1);          /* A */
    *(uint16_t*)(q + qlen + 2) = net_bswap16(1);      /* IN */
    qlen += 4;

    uint16_t sport = (uint16_t)(DNS_PORT_BASE + (net_rand32() % 12000));
    int sock = udp_bind(sport);
    if (sock < 0) return 0;
    udp_set_owner(sock, owner);

    uint8_t resp[UDP_DGRAM_MAX];
    int result = 0;
    for (int attempt = 0; attempt < 3 && result == 0; attempt++) {
        if (udp_send_from(sport, net_cfg.dns, 53, q, (uint16_t)qlen) != 0) continue;
        uint32_t end = timer_get_ticks() + 200;       /* 2 s per attempt */
        while (net_time_before(timer_get_ticks(), end)) {
            uint32_t left = end - timer_get_ticks();
            uint32_t from_ip = 0;
            uint16_t from_port = 0;
            int n = udp_recv(sock, resp, sizeof(resp), &from_ip, &from_port, left > 20 ? 20 : left);
            if (n <= 0) continue;
            if (from_ip != net_cfg.dns || from_port != 53) continue;   /* not from our resolver */
            uint32_t ip = 0, ttl = 0;
            int r = parse_response(resp, n, id, &ip, &ttl);
            if (r == 1) {
                *out_ip = ip;
                if (ttl > 300) ttl = 300;
                if (ttl < 10) ttl = 10;
                dns_cache_t* c = &cache[cache_next++ % DNS_CACHE];
                strcpy(c->name, name);
                c->ip = ip;
                c->expires = timer_get_ticks() + ttl * TIMER_HZ;
                c->valid = 1;
                result = 1;
                break;
            }
            if (r == 0) { result = -2; break; }       /* definitive negative answer */
        }
    }
    udp_unbind(sock);
    return result == 1 ? 1 : 0;
}
