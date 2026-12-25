/* ARP: asking who has an IPv4 address, and answering for ours. */
#include "net_internal.h"
#include "string.h"

static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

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

void arp_learn(uint32_t ip, const uint8_t* mac) {
    if (ip != 0 && ip != 0xFFFFFFFFu) neigh_learn(net_v4(ip), mac);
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
    if (net_cfg.configured) send_arp(1, bcast, net_cfg.ip, net_cfg.ip);
}

int arp_request(uint32_t ip) { return send_arp(1, bcast, net_cfg.ip, ip); }
