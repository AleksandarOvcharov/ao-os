/* Our own addresses. Each gets a random lower half, new at every start, and not one made of the card's MAC,
 * by which every site could follow this computer around. */
#include "ip6_internal.h"

#define a6 net_cfg6.addr

static void renumber(int slot) {
    for (int i = 8; i < 16; i += 4) {
        uint32_t r = net_rand32();
        memcpy(a6[slot].ip.b + i, &r, 4);
    }
    a6[slot].state = NET6_TRYING;
    a6[slot].asked = 0;
}

void ip6_start(void) {
    a6[0].ip = (net_addr_t){{0xFE, 0x80}};
    a6[0].on_link = 1;
    a6[0].preferred = a6[0].valid = NET6_FOREVER;
    renumber(0);
    router_start();
}

void ip6_stop(void) {
    uint64_t fl = net_irq_save();
    memset(&net_cfg6, 0, sizeof net_cfg6);
    net_irq_restore(fl);
}

int ip6_slot(net_addr_t ip) {
    for (int i = 0; i < NET6_ADDRS; i++)
        if (a6[i].state && net_addr_eq(a6[i].ip, ip)) return i;
    return -1;
}

net_addr_t ip6_group_of(net_addr_t ip) {
    net_addr_t g = {{0xFF, 0x02, [11] = 1, [12] = 0xFF}};
    memcpy(g.b + 13, ip.b + 13, 3);
    return g;
}

int ip6_ours(net_addr_t dst) {
    if (!ip6_multicast(dst)) {
        int slot = ip6_slot(dst);
        return slot >= 0 && a6[slot].state == NET6_READY;
    }
    if (net_addr_eq(dst, (net_addr_t){{0xFF, 0x02, [15] = 1}})) return 1;       /* everyone here */
    for (int i = 0; i < NET6_ADDRS; i++)
        if (a6[i].state && net_addr_eq(dst, ip6_group_of(a6[i].ip))) return 1;
    return 0;
}

void ip6_taken(int slot) { renumber(slot); }

static int common_bits(net_addr_t a, net_addr_t b) {
    int n = 0;
    while (n < 128 && !((a.b[n / 8] ^ b.b[n / 8]) >> (7 - n % 8) & 1)) n++;
    return n;
}

/* The one most like dst; one whose time is running out only if there is no other. */
int ip6_source(net_addr_t dst, net_addr_t* src) {
    int best = -1, most = -1;
    if (net_addr_none(ip6_next_hop(dst))) return 0;
    for (int i = 0; i < NET6_ADDRS; i++) {
        if (a6[i].state != NET6_READY || (i == 0) != (ip6_link_local(dst) || ip6_multicast(dst))) continue;
        int like = common_bits(a6[i].ip, dst) + (a6[i].preferred ? 128 : 0);
        if (like > most) { most = like; best = i; }
    }
    if (best < 0) return 0;
    *src = a6[best].ip;
    return 1;
}

/* dst itself, the router, or no address. */
net_addr_t ip6_next_hop(net_addr_t dst) {
    if (ip6_link_local(dst) || ip6_multicast(dst) || net_addr_none(dst)) return dst;
    for (int i = 1; i < NET6_ADDRS; i++)
        if (a6[i].state && a6[i].on_link && memcmp(a6[i].ip.b, dst.b, 8) == 0) return dst;
    return net_cfg6.router_left ? net_cfg6.router : (net_addr_t){{0}};
}

/* A router announced this /64: take an address in it, or keep the one we have for longer. */
void ip6_prefix(net_addr_t prefix, int on_link, uint32_t preferred, uint32_t valid) {
    int slot = -1;
    for (int i = NET6_ADDRS - 1; i > 0; i--) {
        if (!a6[i].state) slot = i;
        else if (memcmp(a6[i].ip.b, prefix.b, 8) == 0) { slot = i; break; }
    }
    if (slot < 0) return;
    if (!a6[slot].state) {
        if (!valid) return;
        a6[slot].ip = prefix;
        a6[slot].valid = valid;
        renumber(slot);
    } else if (valid > 7200 || valid > a6[slot].valid) {
        a6[slot].valid = valid;
    } else if (a6[slot].valid > 7200) {
        a6[slot].valid = 7200;              /* so that one forged message cannot take it away (RFC 4862, 5.5.3) */
    }
    a6[slot].preferred = preferred;
    a6[slot].on_link = (uint8_t)on_link;
}

static void count_down(uint32_t* left) { if (*left && *left != NET6_FOREVER) (*left)--; }

static void second(void) {
    for (int i = 0; i < NET6_ADDRS; i++)
        if (a6[i].state == NET6_TRYING && !a6[i].asked) mld_due = 1;
    if (mld_due) mld_report();
    for (int i = 0; i < NET6_ADDRS; i++) {
        if (!a6[i].state) continue;
        count_down(&a6[i].preferred);
        count_down(&a6[i].valid);
        if (!a6[i].valid) a6[i].state = NET6_FREE;
        if (a6[i].state != NET6_TRYING) continue;
        if (!a6[i].asked) {
            a6[i].asked = nd_solicit(a6[i].ip, 1) == 0;
        } else {                            /* nobody objected for a second */
            a6[i].state = NET6_READY;
            if (i == 0) mld_due = 1;        /* the first report had no sender yet */
        }
    }
    count_down(&net_cfg6.router_left);
    count_down(&net_cfg6.dns_left);
    router_second();
}

void ip6_tick(void) {
    static uint32_t ticks;
    if (!a6[0].state || ++ticks < TIMER_HZ) return;
    ticks = 0;
    net_poll();                             /* not every card has an interrupt */
    second();
}
