/* ARP cache and resolution. */
#include "net_internal.h"
#include "string.h"

#define ARP_SLOTS     16
#define ARP_TTL_TICKS 6000   /* 60 s at 100 Hz */

typedef struct {
    uint32_t ip;
    uint8_t mac[6];
    uint32_t updated;
    int valid;
} arp_entry_t;

static arp_entry_t cache[ARP_SLOTS];

static void expire(void) {
    uint32_t now = timer_get_ticks();
    int n = 0;
    for (int i = 0; i < ARP_SLOTS; i++) {
        if (cache[i].valid && (uint32_t)(now - cache[i].updated) > ARP_TTL_TICKS) cache[i].valid = 0;
        if (cache[i].valid) n++;
    }
    net_status.arp_entries = (uint32_t)n;
}

int arp_count(void) { expire(); return (int)net_status.arp_entries; }

void arp_learn(uint32_t ip, const uint8_t* mac) {
    if (ip == 0 || ip == 0xFFFFFFFFu) return;
    int slot = -1, oldest = 0;
    for (int i = 0; i < ARP_SLOTS; i++) {
        if (cache[i].valid && cache[i].ip == ip) { slot = i; break; }
        if (!cache[i].valid && slot < 0) slot = i;
        if (cache[i].valid && (uint32_t)(cache[i].updated - cache[oldest].updated) > 0x80000000u) oldest = i;
    }
    if (slot < 0) slot = oldest;
    cache[slot].ip = ip;
    memcpy(cache[slot].mac, mac, 6);
    cache[slot].updated = timer_get_ticks();
    cache[slot].valid = 1;
    expire();
}

static arp_entry_t* lookup(uint32_t ip) {
    expire();
    for (int i = 0; i < ARP_SLOTS; i++)
        if (cache[i].valid && cache[i].ip == ip) return &cache[i];
    return 0;
}

static void put16(uint8_t* p, uint16_t v) { *(uint16_t*)p = net_bswap16(v); }
static void put32(uint8_t* p, uint32_t v) { *(uint32_t*)p = net_bswap32(v); }

static int send_arp(uint16_t op, const uint8_t* dst_mac, uint32_t spa, uint32_t tpa) {
    uint8_t p[42];
    memset(p, 0, sizeof(p));
    memcpy(p, dst_mac, 6);
    memcpy(p + 6, net_status.mac, 6);
    put16(p + 12, ETH_TYPE_ARP);
    put16(p + 14, 1);
    put16(p + 16, ETH_TYPE_IPV4);
    p[18] = 6; p[19] = 4;
    put16(p + 20, op);
    memcpy(p + 22, net_status.mac, 6);
    put32(p + 28, spa);
    if (op == 2) memcpy(p + 32, dst_mac, 6);
    put32(p + 38, tpa);
    return net_send_packet(p, sizeof(p));
}

void arp_input(const uint8_t* frame, uint16_t len) {
    if (len < 42) return;
    uint16_t op = net_bswap16(*(const uint16_t*)(frame + 20));
    uint32_t spa = net_bswap32(*(const uint32_t*)(frame + 28));
    uint32_t tpa = net_bswap32(*(const uint32_t*)(frame + 38));
    arp_learn(spa, frame + 22);
    if (op == 1 && net_cfg.configured && tpa == net_cfg.ip)
        send_arp(2, frame + 22, net_cfg.ip, spa);
}

/* Gratuitous ARP so neighbours/gateway learn our address right after DHCP. */
void arp_send_announce(void) {
    static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (net_cfg.configured) send_arp(1, bcast, net_cfg.ip, net_cfg.ip);
}

int arp_cached_or_request(uint32_t ip) {
    static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (lookup(ip)) return 1;
    send_arp(1, bcast, net_cfg.ip, ip);
    return 0;
}

int arp_resolve(uint32_t ip, uint8_t mac_out[6]) {
    static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    if (ip == 0xFFFFFFFFu) { memcpy(mac_out, bcast, 6); return 0; }

    arp_entry_t* e = lookup(ip);
    if (!e && !net_in_poll()) {
        net_poll();
        e = lookup(ip);
    }
    for (int attempt = 0; attempt < 3 && !e; attempt++) {
        if (send_arp(1, bcast, net_cfg.ip, ip) != 0) return -1;
        if (net_in_poll()) return -2;   /* can't wait inside the RX loop; caller drops the packet */
        uint32_t end = timer_get_ticks() + 50;
        while (net_time_before(timer_get_ticks(), end)) {
            net_poll();
            e = lookup(ip);
            if (e) break;
            asm volatile("pause");
        }
    }
    if (!e) return -2;
    memcpy(mac_out, e->mac, 6);
    return 0;
}

int net_format_arp_cache(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    expire();
    net_append_str(buffer, &pos, max_size, "IP MAC\n");
    for (int i = 0; i < ARP_SLOTS; i++) {
        if (!cache[i].valid) continue;
        net_append_ip(buffer, &pos, max_size, cache[i].ip);
        net_append_str(buffer, &pos, max_size, " ");
        net_append_mac(buffer, &pos, max_size, cache[i].mac);
        net_append_str(buffer, &pos, max_size, " age=");
        net_append_u32(buffer, &pos, max_size, (uint32_t)(timer_get_ticks() - cache[i].updated));
        net_append_str(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
