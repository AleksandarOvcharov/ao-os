/* UDP: a few bindable sockets (a short datagram queue each) plus the legacy
 * "last datagram to an unbound port" buffer behind udp-listen. */
#include "net_internal.h"
#include "string.h"

#define UDP_MAX_SOCKS 8
#define UDP_QUEUE     4

typedef struct {
    uint32_t src_ip;
    uint16_t src_port;
    uint16_t len;
    uint8_t data[UDP_DGRAM_MAX];
} datagram_t;

typedef struct {
    int used;
    uint16_t port;
    uint64_t owner;             /* process that may use it; 0 = the kernel */
    int head, count;
    datagram_t queue[UDP_QUEUE];
} udp_sock_t;

typedef struct {
    uint32_t src_ip;
    uint16_t src_port, dst_port, len;
    char data[128];
    int valid;
} last_udp_t;

static udp_sock_t socks[UDP_MAX_SOCKS];
static last_udp_t last_udp;

int udp_bind(uint16_t port) {
    uint64_t fl = net_irq_save();
    int id = -1;
    for (int i = 0; i < UDP_MAX_SOCKS; i++)
        if (socks[i].used && socks[i].port == port) { net_irq_restore(fl); return -1; }
    for (int i = 0; i < UDP_MAX_SOCKS && id < 0; i++)
        if (!socks[i].used) id = i;
    if (id >= 0) {
        memset(&socks[id], 0, sizeof(socks[id]));
        socks[id].used = 1;
        socks[id].port = port;
    }
    net_irq_restore(fl);
    return id;
}

void udp_unbind(int sock) {
    if (sock < 0 || sock >= UDP_MAX_SOCKS) return;
    uint64_t fl = net_irq_save();
    socks[sock].used = 0;
    socks[sock].count = 0;
    net_irq_restore(fl);
}

void udp_set_owner(int sock, uint64_t owner) {
    if (sock >= 0 && sock < UDP_MAX_SOCKS) socks[sock].owner = owner;
}

int udp_owned(int sock, uint64_t owner) {
    return sock >= 0 && sock < UDP_MAX_SOCKS && socks[sock].used && socks[sock].owner == owner;
}

void udp_release_owner(uint64_t owner) {
    if (owner == 0) return;
    for (int i = 0; i < UDP_MAX_SOCKS; i++)
        if (socks[i].used && socks[i].owner == owner) udp_unbind(i);
}

void udp_input(const uint8_t* ip, uint8_t ihl, uint16_t total) {
    const uint8_t* udp = ip + ihl;
    uint16_t udp_total = (uint16_t)(total - ihl);
    if (udp_total < 8) { net_status.dropped++; return; }
    uint16_t udp_len = net_bswap16(*(const uint16_t*)(udp + 4));
    if (udp_len < 8 || udp_len > udp_total) { net_status.dropped++; return; }
    uint32_t src = net_bswap32(*(const uint32_t*)(ip + 12));
    uint32_t dst = net_bswap32(*(const uint32_t*)(ip + 16));
    if (*(const uint16_t*)(udp + 6) != 0 &&
        net_l4_csum(src, dst, IP_PROTO_UDP, udp, udp_len) != 0) {
        net_status.checksum_errors++;
        return;
    }

    uint16_t sport = net_bswap16(*(const uint16_t*)udp);
    uint16_t dport = net_bswap16(*(const uint16_t*)(udp + 2));
    uint16_t plen = (uint16_t)(udp_len - 8);

    for (int i = 0; i < UDP_MAX_SOCKS; i++) {
        if (!socks[i].used || socks[i].port != dport) continue;
        if (socks[i].count == UDP_QUEUE) return;  /* queue full: drop */
        if (plen > UDP_DGRAM_MAX) plen = UDP_DGRAM_MAX;
        datagram_t* d = &socks[i].queue[(socks[i].head + socks[i].count) % UDP_QUEUE];
        memcpy(d->data, udp + 8, plen);
        d->len = plen;
        d->src_ip = src;
        d->src_port = sport;
        socks[i].count++;
        return;
    }

    last_udp.src_ip = src;
    last_udp.src_port = sport;
    last_udp.dst_port = dport;
    last_udp.len = plen > sizeof(last_udp.data) - 1 ? (uint16_t)(sizeof(last_udp.data) - 1) : plen;
    memcpy(last_udp.data, udp + 8, last_udp.len);
    last_udp.data[last_udp.len] = '\0';
    last_udp.valid = 1;
}

int udp_recv(int sock, void* buf, uint16_t max, uint32_t* src_ip, uint16_t* src_port,
             uint32_t timeout_ticks) {
    if (sock < 0 || sock >= UDP_MAX_SOCKS || !socks[sock].used) return -1;
    uint32_t end = timer_get_ticks() + timeout_ticks;
    do {
        if (!socks[sock].count) net_poll();
        if (socks[sock].count) {
            uint64_t fl = net_irq_save();
            const datagram_t* d = &socks[sock].queue[socks[sock].head];
            uint16_t n = d->len < max ? d->len : max;
            memcpy(buf, d->data, n);
            if (src_ip) *src_ip = d->src_ip;
            if (src_port) *src_port = d->src_port;
            socks[sock].head = (socks[sock].head + 1) % UDP_QUEUE;
            socks[sock].count--;
            net_irq_restore(fl);
            return n ? n : 1;   /* never report an empty datagram as "timeout" */
        }
        asm volatile("pause");
    } while (net_time_before(timer_get_ticks(), end));
    return 0;
}

static int build_and_send(uint16_t sport, uint32_t src, uint32_t dst, uint16_t dport,
                          const void* data, uint16_t len, int broadcast) {
    if (len > UDP_DGRAM_MAX) return -1;
    uint8_t seg[8 + UDP_DGRAM_MAX];
    uint16_t udp_len = (uint16_t)(8 + len);
    *(uint16_t*)(seg + 0) = net_bswap16(sport);
    *(uint16_t*)(seg + 2) = net_bswap16(dport);
    *(uint16_t*)(seg + 4) = net_bswap16(udp_len);
    *(uint16_t*)(seg + 6) = 0;
    if (len) memcpy(seg + 8, data, len);
    uint16_t c = net_l4_csum(src, dst, IP_PROTO_UDP, seg, udp_len);
    *(uint16_t*)(seg + 6) = c ? c : 0xFFFF;
    return broadcast ? ip_send_broadcast(src, IP_PROTO_UDP, seg, udp_len)
                     : ip_send(dst, IP_PROTO_UDP, seg, udp_len);
}

int udp_send_from(uint16_t sport, uint32_t dst, uint16_t dport, const void* data, uint16_t len) {
    return build_and_send(sport, net_cfg.ip, dst, dport, data, len, 0);
}

int udp_send_broadcast(uint16_t sport, uint16_t dport, const void* data, uint16_t len) {
    uint32_t src = net_cfg.configured ? net_cfg.ip : 0;
    return build_and_send(sport, src, 0xFFFFFFFFu, dport, data, len, 1);
}

/* Legacy shell helper: fire-and-forget datagram from a fixed source port. */
int net_send_udp(uint32_t ip, uint16_t port, const char* data, uint16_t len) {
    if (!data || len > 256 || net_status.driver == NET_DRIVER_NONE) return -1;
    net_poll();
    int r = udp_send_from(49152, ip, port, data, len);
    if (r == -2) return 0;   /* unresolved - same "timed out" convention as before */
    return r;
}

int net_format_udp(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    if (!last_udp.valid) {
        net_append_str(buffer, &pos, max_size, "no udp packets\n");
    } else {
        net_append_str(buffer, &pos, max_size, "src=");
        net_append_ip(buffer, &pos, max_size, last_udp.src_ip);
        net_append_str(buffer, &pos, max_size, ":");
        net_append_u32(buffer, &pos, max_size, last_udp.src_port);
        net_append_str(buffer, &pos, max_size, " dst=");
        net_append_u32(buffer, &pos, max_size, last_udp.dst_port);
        net_append_str(buffer, &pos, max_size, " data=");
        net_append_str(buffer, &pos, max_size, last_udp.data);
        net_append_str(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
