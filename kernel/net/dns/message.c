/* DNS messages (RFC 1035). */
#include "dns_internal.h"

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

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

int parse_response(const uint8_t* b, int len, uint16_t id, uint16_t type, net_addr_t* ip, uint32_t* ttl) {
    if (len < 12) return -1;
    if (net_read16(b) != id) return -1;
    uint16_t flags = net_read16(b + 2);
    if (!(flags & 0x8000)) return -1;                 /* not a response */
    if ((flags & 0x000F) != 0) return 0;              /* NXDOMAIN, SERVFAIL, ... */
    uint16_t qd = net_read16(b + 4);
    uint16_t an = net_read16(b + 6);
    int p = 12;
    for (int i = 0; i < qd; i++) {
        p = skip_name(b, len, p);
        if (p < 0 || p + 4 > len) return -1;
        p += 4;
    }
    for (int i = 0; i < an; i++) {
        p = skip_name(b, len, p);
        if (p < 0 || p + 10 > len) return -1;
        uint16_t kind = net_read16(b + p);
        uint16_t cls  = net_read16(b + p + 2);
        uint32_t t    = net_read32(b + p + 4);
        uint16_t rdl  = net_read16(b + p + 8);
        p += 10;
        if (p + rdl > len) return -1;
        if (kind == type && cls == 1 && rdl == (type == DNS_A ? 4 : 16)) {
            if (type == DNS_A) *ip = net_v4(net_read32(b + p));
            else memcpy(ip->b, b + p, 16);
            *ttl = t;
            return 1;
        }
        p += rdl;                                      /* CNAME etc: keep scanning */
    }
    return 0;
}

int build_query(uint8_t* q, uint16_t id, const char* name, uint16_t type) {
    memset(q, 0, 12);
    *(uint16_t*)q = net_bswap16(id);
    *(uint16_t*)(q + 2) = net_bswap16(0x0100);        /* recursion desired */
    *(uint16_t*)(q + 4) = net_bswap16(1);
    int n = encode_name(name, q + 12, 256);
    if (n < 0) return -1;
    uint8_t* end = q + 12 + n;                        /* at any address */
    end[0] = (uint8_t)(type >> 8); end[1] = (uint8_t)type;
    end[2] = 0; end[3] = 1;                           /* IN */
    return 16 + n;
}
