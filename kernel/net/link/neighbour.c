/* The hardware addresses of the neighbours, asked for with ARP (IPv4) or neighbour discovery (IPv6). */
#include "net_internal.h"
#include "string.h"

#define SLOTS     32
#define TTL_TICKS 6000   /* 60 s at 100 Hz */

typedef struct {
    net_addr_t ip;
    uint8_t mac[6];
    uint32_t updated;
    int valid;
} neighbour_t;

static neighbour_t cache[SLOTS];

static void expire(void) {
    uint32_t now = timer_get_ticks();
    int n = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (cache[i].valid && (uint32_t)(now - cache[i].updated) > TTL_TICKS) cache[i].valid = 0;
        if (cache[i].valid) n++;
    }
    net_status.arp_entries = (uint32_t)n;
}

void neigh_learn(net_addr_t ip, const uint8_t* mac) {
    int slot = -1, oldest = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (net_addr_eq(cache[i].ip, ip)) { slot = i; break; }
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

static neighbour_t* lookup(net_addr_t ip) {
    expire();
    for (int i = 0; i < SLOTS; i++)
        if (cache[i].valid && net_addr_eq(cache[i].ip, ip)) return &cache[i];
    return 0;
}

/* Also one whose time is over. */
static neighbour_t* remembered(net_addr_t ip) {
    for (int i = 0; i < SLOTS; i++)
        if (net_addr_eq(cache[i].ip, ip)) return &cache[i];
    return 0;
}

static int ask(net_addr_t ip) { return net_is_v4(ip) ? arp_request(net_to_v4(ip)) : nd_solicit(ip, 0); }

/* mac may be 0. old: one whose time is over will do. */
static int find(net_addr_t ip, uint8_t* mac, int old) {
    uint64_t fl = net_lock();
    const neighbour_t* e = lookup(ip);
    if (!e && old) e = remembered(ip);
    if (e && mac) memcpy(mac, e->mac, 6);
    net_unlock(fl);
    return e != 0;
}

int neigh_cached(net_addr_t ip) { return find(ip, 0, 0); }

int neigh_cached_or_request(net_addr_t ip) {
    if (find(ip, 0, 0)) return 1;
    ask(ip);
    return 0;
}

int neigh_resolve(net_addr_t ip, uint8_t mac_out[6]) {
    if (find(ip, mac_out, 0)) return 0;
    if (!net_in_poll()) {
        net_poll();
        if (find(ip, mac_out, 0)) return 0;
    }
    for (int attempt = 0; attempt < 3; attempt++) {
        if (ask(ip) != 0) return -1;
        if (net_in_poll()) return find(ip, mac_out, 1) ? 0 : -2;    /* it can't wait here: until the answer the old address will do */
        uint32_t end = timer_get_ticks() + 50;
        while (net_time_before(timer_get_ticks(), end)) {
            net_poll();
            if (find(ip, mac_out, 0)) return 0;
            asm volatile("pause");
        }
    }
    return -2;
}

int net_format_arp_cache(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    uint64_t fl = net_lock();
    expire();
    net_append_str(buffer, &pos, max_size, "IP MAC\n");
    for (int i = 0; i < SLOTS; i++) {
        if (!cache[i].valid) continue;
        net_append_addr(buffer, &pos, max_size, cache[i].ip);
        net_append_str(buffer, &pos, max_size, " ");
        net_append_mac(buffer, &pos, max_size, cache[i].mac);
        net_append_str(buffer, &pos, max_size, " age=");
        net_append_u32(buffer, &pos, max_size, (uint32_t)(timer_get_ticks() - cache[i].updated));
        net_append_str(buffer, &pos, max_size, "\n");
    }
    net_unlock(fl);
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
