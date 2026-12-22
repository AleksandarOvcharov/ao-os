/* Byte order, checksums and tiny string formatters shared by the net stack. */
#include "crypto.h"
#include "net_internal.h"
#include "string.h"

uint16_t net_read16(const void* p) { uint16_t v; memcpy(&v, p, 2); return net_bswap16(v); }
uint32_t net_read32(const void* p) { uint32_t v; memcpy(&v, p, 4); return net_bswap32(v); }

uint32_t net_csum_acc(const void* data, uint32_t len, uint32_t sum) {
    const uint8_t* p = (const uint8_t*)data;
    while (len > 1) {
        sum += (uint16_t)((p[0] << 8) | p[1]);
        p += 2;
        len -= 2;
    }
    if (len) sum += (uint16_t)(p[0] << 8);
    return sum;
}

uint16_t net_csum_finish(uint32_t sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return net_bswap16((uint16_t)~sum);
}

uint16_t net_csum(const void* data, uint32_t len) {
    return net_csum_finish(net_csum_acc(data, len, 0));
}

uint16_t net_l4_csum(uint32_t src, uint32_t dst, uint8_t proto, const void* seg, uint16_t len) {
    uint8_t pseudo[12];
    *(uint32_t*)(pseudo + 0) = net_bswap32(src);
    *(uint32_t*)(pseudo + 4) = net_bswap32(dst);
    pseudo[8] = 0;
    pseudo[9] = proto;
    *(uint16_t*)(pseudo + 10) = net_bswap16(len);
    uint32_t sum = net_csum_acc(pseudo, 12, 0);
    sum = net_csum_acc(seg, len, sum);
    return net_csum_finish(sum);
}

uint32_t net_rand32(void) {
    uint32_t value = 0;
    if (random_bytes(&value, sizeof(value)) != 0)
        value = timer_get_ticks() * 2654435761u;     /* still distinct per tick */
    return value;
}

void net_append_str(char* b, uint32_t* p, uint32_t max, const char* s) {
    while (*s && *p + 1 < max) b[(*p)++] = *s++;
}

void net_append_u32(char* b, uint32_t* p, uint32_t max, uint32_t v) {
    char tmp[16];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v && n < (int)sizeof(tmp)) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n > 0 && *p + 1 < max) b[(*p)++] = tmp[--n];
}

static void append_hex2(char* b, uint32_t* p, uint32_t max, uint8_t v) {
    const char* h = "0123456789abcdef";
    if (*p + 2 >= max) return;
    b[(*p)++] = h[v >> 4];
    b[(*p)++] = h[v & 0x0F];
}

void net_append_ip(char* b, uint32_t* p, uint32_t max, uint32_t ip) {
    net_append_u32(b, p, max, (ip >> 24) & 0xFF); net_append_str(b, p, max, ".");
    net_append_u32(b, p, max, (ip >> 16) & 0xFF); net_append_str(b, p, max, ".");
    net_append_u32(b, p, max, (ip >> 8) & 0xFF);  net_append_str(b, p, max, ".");
    net_append_u32(b, p, max, ip & 0xFF);
}

void net_append_mac(char* b, uint32_t* p, uint32_t max, const uint8_t* mac) {
    for (int i = 0; i < 6; i++) {
        if (i) net_append_str(b, p, max, ":");
        append_hex2(b, p, max, mac[i]);
    }
}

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
