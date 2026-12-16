/* Building and parsing DHCP messages. */
#include "dhcp_internal.h"

static uint8_t* put_opt(uint8_t* p, uint8_t code, uint8_t len, const void* v) {
    *p++ = code;
    *p++ = len;
    memcpy(p, v, len);
    return p + len;
}

uint16_t build(uint8_t* b, uint8_t type, uint32_t xid, uint32_t req_ip, uint32_t server) {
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

int parse(const uint8_t* b, uint16_t len, uint32_t xid, dhcp_reply_t* out) {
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
