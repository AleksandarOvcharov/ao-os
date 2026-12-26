/* Addresses of both kinds: comparing, reading and writing them. */
#include "net_internal.h"
#include "string.h"

static const uint8_t v4_prefix[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};

net_addr_t net_v4(uint32_t ip) {
    net_addr_t a;
    memcpy(a.b, v4_prefix, 12);
    ip = net_bswap32(ip);
    memcpy(a.b + 12, &ip, 4);
    return a;
}

int net_is_v4(net_addr_t a) { return memcmp(a.b, v4_prefix, 12) == 0; }

uint32_t net_to_v4(net_addr_t a) { return net_is_v4(a) ? net_read32(a.b + 12) : 0; }

int net_addr_eq(net_addr_t a, net_addr_t b) { return memcmp(a.b, b.b, 16) == 0; }

int net_addr_none(net_addr_t a) { return net_addr_eq(a, (net_addr_t){{0}}); }

uint32_t net_parse_ipv4(const char* s) {
    uint32_t parts[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') {
            parts[i] = parts[i] * 10 + (uint32_t)(*s - '0');
            if (parts[i] > 255) return 0;
            s++;
        }
        if (i < 3) { if (*s != '.') return 0; s++; }
    }
    if (*s != '\0') return 0;   /* trailing garbage: "1.2.3.4abc" is not an address */
    return (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* s up to end. The groups behind a "::" are moved to the end of the address. */
static int parse_ipv6(const char* s, const char* end, net_addr_t* out) {
    int at = 0, gap = -1;
    memset(out, 0, sizeof(*out));
    if (end - s >= 2 && s[0] == ':' && s[1] == ':') { gap = 0; s += 2; }
    while (s < end) {
        uint32_t v = 0;
        int digits = 0, d;
        const char* group = s;
        while (s < end && (d = hex_digit(*s)) >= 0) { v = v << 4 | (uint32_t)d; s++; if (++digits > 4) return 0; }
        if (s < end && *s == '.') {                          /* "::ffff:1.2.3.4" */
            char dotted[16];
            if (at > 12 || end - group >= (long)sizeof(dotted)) return 0;
            memcpy(dotted, group, (size_t)(end - group));
            dotted[end - group] = '\0';
            uint32_t ip = net_bswap32(net_parse_ipv4(dotted));
            if (!ip) return 0;
            memcpy(out->b + at, &ip, 4);
            at += 4;
            break;
        }
        if (!digits || at > 14) return 0;
        out->b[at++] = (uint8_t)(v >> 8);
        out->b[at++] = (uint8_t)v;
        if (s == end) break;
        if (*s++ != ':' || s == end) return 0;
        if (*s == ':') {
            if (gap >= 0) return 0;
            gap = at;
            s++;
        }
    }
    if (gap < 0) return at == 16;
    if (at > 14) return 0;
    for (int i = at - 1; i >= gap; i--) { out->b[i + 16 - at] = out->b[i]; out->b[i] = 0; }
    return 1;
}

int net_parse_addr(const char* s, net_addr_t* out) {
    uint32_t ip = net_parse_ipv4(s);
    if (ip || strcmp(s, "0.0.0.0") == 0) { *out = net_v4(ip); return 1; }        /* that one is how a rule names everyone: 0.0.0.0/0 */
    const char* end = s + strlen(s);
    if (*s == '[' && end[-1] == ']' && end - s > 2) { s++; end--; }       /* as in a web address */
    return parse_ipv6(s, end, out);
}

/* IPv6 as RFC 5952 wants it: small letters, the longest run of zeros as "::". */
void net_append_addr(char* b, uint32_t* p, uint32_t max, net_addr_t a) {
    if (net_is_v4(a)) { net_append_ip(b, p, max, net_to_v4(a)); return; }
    int best = -1, longest = 1;
    for (int i = 0, run = 0; i < 8; i++) {
        run = net_read16(a.b + 2 * i) ? 0 : run + 1;
        if (run > longest) { longest = run; best = i - run + 1; }
    }
    for (int i = 0; i < 8; i++) {
        if (i == best) {
            net_append_str(b, p, max, "::");
            i += longest - 1;
            continue;
        }
        if (i && i != best + longest) net_append_str(b, p, max, ":");
        uint16_t v = net_read16(a.b + 2 * i);
        char digits[5];
        int n = 0;
        for (int shift = 12; shift >= 0; shift -= 4)
            if (v >> shift || !shift) digits[n++] = "0123456789abcdef"[v >> shift & 15];
        digits[n] = '\0';
        net_append_str(b, p, max, digits);
    }
}

void net_append_peer(char* b, uint32_t* p, uint32_t max, net_addr_t a, uint16_t port) {
    int v4 = net_is_v4(a);
    if (!v4) net_append_str(b, p, max, "[");
    net_append_addr(b, p, max, a);
    net_append_str(b, p, max, v4 ? ":" : "]:");
    net_append_u32(b, p, max, port);
}

void net_addr_text(net_addr_t a, char out[NET_ADDR_TEXT]) {
    uint32_t n = 0;
    net_append_addr(out, &n, NET_ADDR_TEXT, a);
    out[n] = '\0';
}
