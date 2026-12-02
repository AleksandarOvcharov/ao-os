#include "net.h"
#include "pci.h"
#include "io.h"
#include "string.h"
#include "klog.h"
#include "idt.h"
#include "timer.h"

#define ETH_TYPE_ARP  0x0806
#define ETH_TYPE_IPV4 0x0800
#define IP_PROTO_ICMP 1
#define IP_PROTO_UDP  17
#define IP_PROTO_TCP  6

#define TCP_FLAG_FIN 0x01
#define TCP_FLAG_SYN 0x02
#define TCP_FLAG_RST 0x04
#define TCP_FLAG_PSH 0x08
#define TCP_FLAG_ACK 0x10

#define NE_CR     0x00
#define NE_PSTART 0x01
#define NE_PSTOP  0x02
#define NE_BNRY   0x03
#define NE_TPSR   0x04
#define NE_TBCR0  0x05
#define NE_ISR    0x07
#define NE_RSAR0  0x08
#define NE_RBCR0  0x0A
#define NE_RCR    0x0C
#define NE_TCR    0x0D
#define NE_DCR    0x0E
#define NE_IMR    0x0F
#define NE_DATA   0x10
#define NE_CURR   0x07

#define NE_TX_PAGE    0x40
#define NE_RX_START   0x46
#define NE_RX_STOP    0x80
#define LOCAL_IP      0x0A00020FULL

static net_status_t status;

typedef struct {
    uint32_t ip;
    uint8_t mac[6];
    uint64_t updated;
    int valid;
} arp_entry_t;

typedef struct {
    uint32_t src_ip;
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t len;
    char data[128];
    int valid;
} udp_packet_t;

/* Single global TCP connection - client/active-open only, one at a time,
 * same "one piece of global state" style as arp_cache[]/last_udp above.
 * No retransmission of data segments (matches the existing ICMP/UDP code,
 * which doesn't retransmit either), one retry-with-backoff for the SYN
 * handshake only, and out-of-order segments are dropped rather than
 * reassembled. Sufficient for talking to a real server over a LAN/QEMU
 * link, not a production TCP stack - see net_tcp_connect()'s comment. */
typedef enum {
    TCP_CLOSED = 0,
    TCP_SYN_SENT,
    TCP_ESTABLISHED,
    TCP_FIN_WAIT_1,
    TCP_FIN_WAIT_2,
    TCP_TIME_WAIT
} tcp_state_t;

#define TCP_RX_BUF_SIZE 2048

typedef struct {
    tcp_state_t state;
    uint16_t local_port, remote_port;
    uint32_t remote_ip;
    uint8_t  remote_mac[6];
    uint32_t snd_nxt;   /* next sequence number we'll send */
    uint32_t rcv_nxt;   /* next sequence number we expect from the peer */
    uint8_t  rx_buf[TCP_RX_BUF_SIZE];  /* received, not-yet-read-by-app data */
    uint32_t rx_head, rx_tail, rx_count;
} tcp_conn_t;

static arp_entry_t arp_cache[8];
static uint16_t icmp_seq;
static uint8_t rx_boundary;
static uint32_t pending_ping_ip;
static uint16_t pending_ping_seq;
static udp_packet_t last_udp;
static tcp_conn_t tcp_conn;

#define ARP_TTL_TICKS 6000
#define PING_WAIT_SPINS 120000

static uint16_t bswap16(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }
static uint32_t bswap32(uint32_t v) {
    return ((v & 0x000000FFU) << 24) | ((v & 0x0000FF00U) << 8) |
           ((v & 0x00FF0000U) >> 8) | ((v & 0xFF000000U) >> 24);
}

const char* net_driver_name(net_driver_t driver) {
    switch (driver) {
        case NET_DRIVER_NE2000: return "NE2000";
        case NET_DRIVER_VIRTIO: return "virtio-net";
        default: return "none";
    }
}

static int is_ne2000(uint16_t vendor, uint16_t device) {
    return vendor == 0x10EC && device == 0x8029;
}

static int is_virtio_net(uint16_t vendor, uint16_t device) {
    return vendor == 0x1AF4 && device >= 0x1000 && device <= 0x104F;
}

/* Accumulates the raw (unfolded, uncomplemented) one's-complement sum of
 * `data` into `sum`, so a caller can combine several non-contiguous
 * regions - e.g. TCP's checksum covers a 12-byte pseudo-header that isn't
 * actually part of the segment on the wire - before folding once at the
 * end. You cannot simply add two already-finished (folded+complemented)
 * per-region checksums together and get the right answer; the carries
 * have to be accumulated across the whole thing first. */
static uint32_t checksum_accumulate(const void* data, uint32_t len, uint32_t sum) {
    const uint8_t* p = (const uint8_t*)data;
    while (len > 1) {
        sum += (uint16_t)((p[0] << 8) | p[1]);
        p += 2;
        len -= 2;
    }
    if (len) sum += (uint16_t)(p[0] << 8);
    return sum;
}

/* Returns the checksum already in network byte order, ready to be stored
 * with a native *(uint16_t*) write into a header field. (The sum above is
 * computed on big-endian words, so storing ~sum directly on little-endian
 * x86 would put the two bytes on the wire swapped.) A result of 0 still
 * means "valid" for receive-side verification either way. */
static uint16_t checksum_finish(uint32_t sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return bswap16((uint16_t)~sum);
}

static uint16_t checksum(const void* data, uint32_t len) {
    return checksum_finish(checksum_accumulate(data, len, 0));
}

static void append_str(char* b, uint32_t* p, uint32_t max, const char* s) {
    while (*s && *p + 1 < max) b[(*p)++] = *s++;
}

static void append_u32(char* b, uint32_t* p, uint32_t max, uint32_t v) {
    char tmp[16]; int n = 0;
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

static void append_ip(char* b, uint32_t* p, uint32_t max, uint32_t ip) {
    append_u32(b, p, max, (ip >> 24) & 0xFF); append_str(b, p, max, ".");
    append_u32(b, p, max, (ip >> 16) & 0xFF); append_str(b, p, max, ".");
    append_u32(b, p, max, (ip >> 8) & 0xFF); append_str(b, p, max, ".");
    append_u32(b, p, max, ip & 0xFF);
}

static void append_mac(char* b, uint32_t* p, uint32_t max, const uint8_t* mac) {
    for (int i = 0; i < 6; i++) {
        if (i) append_str(b, p, max, ":");
        append_hex2(b, p, max, mac[i]);
    }
}

static void expire_arp(void) {
    uint64_t now = timer_get_ticks();
    status.arp_entries = 0;
    for (int i = 0; i < 8; i++) {
        if (arp_cache[i].valid && now - arp_cache[i].updated > ARP_TTL_TICKS) arp_cache[i].valid = 0;
        if (arp_cache[i].valid) status.arp_entries++;
    }
}

static uint16_t io_base_from_bar(uint32_t bar) {
    return (uint16_t)(bar & ~0x3U);
}

static void ne2k_init(uint16_t io) {
    outb(io + NE_CR, 0x21);
    outb(io + NE_DCR, 0x49);
    outb(io + NE_RBCR0, 0);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RCR, 0x20);
    outb(io + NE_TCR, 0x02);
    rx_boundary = NE_RX_START;
    outb(io + NE_PSTART, NE_RX_START);
    outb(io + NE_PSTOP, NE_RX_STOP);
    outb(io + NE_BNRY, rx_boundary);
    outb(io + NE_ISR, 0xFF);
    outb(io + NE_IMR, 0x1F);
    outb(io + NE_CR, 0x61);
    outb(io + NE_CURR, NE_RX_START + 1);
    for (int i = 0; i < 6; i++) outb(io + 0x01 + i, status.mac[i]);
    for (int i = 0; i < 8; i++) outb(io + 0x08 + i, 0);
    outb(io + NE_CR, 0x22);
    outb(io + NE_TCR, 0x00);
    outb(io + NE_RCR, 0x04);
}

void net_init(void) {
    memset(&status, 0, sizeof(status));
    memset(arp_cache, 0, sizeof(arp_cache));
    status.initialized = 1;
    status.driver = NET_DRIVER_NONE;
    status.mac[0]=0x52; status.mac[1]=0x54; status.mac[2]=0x00;
    status.mac[3]=0x12; status.mac[4]=0x34; status.mac[5]=0x56;

    pci_device_t* devices = 0;
    int count = pci_get_devices(&devices);
    for (int i = 0; i < count; i++) {
        if (devices[i].class_code != 0x02 || devices[i].subclass != 0x00) continue;

        status.vendor_id = devices[i].vendor_id;
        status.device_id = devices[i].device_id;
        status.bus = devices[i].bus;
        status.slot = devices[i].slot;
        status.function = devices[i].function;
        status.irq = devices[i].interrupt_line;

        if (is_ne2000(devices[i].vendor_id, devices[i].device_id)) {
            status.driver = NET_DRIVER_NE2000;
            status.io_base = io_base_from_bar(devices[i].bar[0]);
            ne2k_init((uint16_t)status.io_base);
            if (status.irq == 10 || status.irq == 11) idt_unmask_irq(status.irq);
            klog_info("Network device initialized: NE2000");
            return;
        }
        if (is_virtio_net(devices[i].vendor_id, devices[i].device_id)) {
            status.driver = NET_DRIVER_VIRTIO;
            status.io_base = io_base_from_bar(devices[i].bar[0]);
            if (status.irq == 10 || status.irq == 11) idt_unmask_irq(status.irq);
            klog_info("Network device detected: virtio-net");
            return;
        }
    }

    klog_warn("No supported network device detected");
}

const net_status_t* net_get_status(void) { return &status; }
int net_arp_init(void) { return status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_ipv4_init(void) { return status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_icmp_init(void) { return status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_udp_init(void) { return status.driver != NET_DRIVER_NONE ? 0 : -1; }
int net_tcp_init(void) { return status.driver != NET_DRIVER_NONE ? 0 : -1; }

void net_irq_handler(uint64_t irq) {
    if (status.driver != NET_DRIVER_NE2000 || irq != status.irq || !status.io_base) return;
    uint16_t io = (uint16_t)status.io_base;
    uint8_t isr = inb(io + NE_ISR);
    if (!isr) return;
    outb(io + NE_ISR, isr);
    status.irq_count++;
    if (isr & 0x15) net_poll();
    if (isr & 0x10) status.rx_errors++;
}

static void arp_cache_put(uint32_t ip, const uint8_t* mac) {
    int slot = -1;
    for (int i = 0; i < 8; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip) { slot = i; break; }
        if (!arp_cache[i].valid && slot < 0) slot = i;
    }
    if (slot < 0) slot = 0;
    arp_cache[slot].ip = ip;
    memcpy(arp_cache[slot].mac, mac, 6);
    arp_cache[slot].updated = timer_get_ticks();
    arp_cache[slot].valid = 1;
    status.arp_entries = 0;
    for (int i = 0; i < 8; i++) if (arp_cache[i].valid) status.arp_entries++;
}

int net_send_packet(const uint8_t* data, uint16_t len) {
    if (!data || len == 0 || status.driver != NET_DRIVER_NE2000 || !status.io_base) return -1;
    uint8_t frame[1536];
    uint16_t out_len = len < 60 ? 60 : len;
    memset(frame, 0, sizeof(frame));
    memcpy(frame, data, len);

    uint16_t io = (uint16_t)status.io_base;
    outb(io + NE_ISR, 0x40);
    outb(io + NE_RBCR0, (uint8_t)(out_len & 0xFF));
    outb(io + NE_RBCR0 + 1, (uint8_t)(out_len >> 8));
    outb(io + NE_RSAR0, 0x00);
    outb(io + NE_RSAR0 + 1, 0x40);
    outb(io + NE_CR, 0x12);
    outsw(io + NE_DATA, frame, (out_len + 1) / 2);
    outb(io + NE_TPSR, 0x40);
    outb(io + NE_TBCR0, (uint8_t)(out_len & 0xFF));
    outb(io + NE_TBCR0 + 1, (uint8_t)(out_len >> 8));
    outb(io + NE_CR, 0x26);
    status.packets_tx++;
    return 0;
}

int net_receive_packet(uint8_t* data, uint16_t* len) {
    if (!data || !len || status.driver != NET_DRIVER_NE2000 || !status.io_base) return -1;
    uint16_t io = (uint16_t)status.io_base;

    outb(io + NE_CR, 0x62);
    uint8_t curr = inb(io + NE_CURR);
    outb(io + NE_CR, 0x22);

    uint8_t packet_page = (uint8_t)(rx_boundary + 1);
    if (packet_page >= NE_RX_STOP) packet_page = NE_RX_START;
    if (packet_page == curr) { *len = 0; return 0; }

    uint8_t hdr[4];
    uint16_t addr = (uint16_t)packet_page << 8;
    outb(io + NE_RBCR0, 4);
    outb(io + NE_RBCR0 + 1, 0);
    outb(io + NE_RSAR0, (uint8_t)(addr & 0xFF));
    outb(io + NE_RSAR0 + 1, (uint8_t)(addr >> 8));
    outb(io + NE_CR, 0x0A);
    insw(io + NE_DATA, hdr, 2);

    uint8_t next_page = hdr[1];
    uint16_t count = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);
    if (next_page < NE_RX_START || next_page >= NE_RX_STOP || count < 4 || count > 1600) {
        status.rx_errors++;
        rx_boundary = curr == NE_RX_START ? (NE_RX_STOP - 1) : (uint8_t)(curr - 1);
        outb(io + NE_BNRY, rx_boundary);
        *len = 0;
        return -1;
    }

    uint16_t payload_len = count - 4;
    uint16_t first = (uint16_t)((NE_RX_STOP - packet_page) << 8);
    if (first > count) first = count;
    uint16_t first_payload = first > 4 ? (uint16_t)(first - 4) : 0;
    if (first_payload > payload_len) first_payload = payload_len;

    outb(io + NE_RBCR0, (uint8_t)(first_payload & 0xFF));
    outb(io + NE_RBCR0 + 1, (uint8_t)(first_payload >> 8));
    outb(io + NE_RSAR0, (uint8_t)((addr + 4) & 0xFF));
    outb(io + NE_RSAR0 + 1, (uint8_t)((addr + 4) >> 8));
    outb(io + NE_CR, 0x0A);
    insw(io + NE_DATA, data, (first_payload + 1) / 2);

    if (first_payload < payload_len) {
        uint16_t rest = payload_len - first_payload;
        outb(io + NE_RBCR0, (uint8_t)(rest & 0xFF));
        outb(io + NE_RBCR0 + 1, (uint8_t)(rest >> 8));
        outb(io + NE_RSAR0, 0);
        outb(io + NE_RSAR0 + 1, NE_RX_START);
        outb(io + NE_CR, 0x0A);
        insw(io + NE_DATA, data + first_payload, (rest + 1) / 2);
    }

    rx_boundary = next_page == NE_RX_START ? (NE_RX_STOP - 1) : (uint8_t)(next_page - 1);
    outb(io + NE_BNRY, rx_boundary);
    outb(io + NE_ISR, 0x01);
    *len = payload_len;
    status.packets_rx++;
    return 1;
}

static arp_entry_t* arp_lookup(uint32_t ip) {
    expire_arp();
    for (int i = 0; i < 8; i++) if (arp_cache[i].valid && arp_cache[i].ip == ip) return &arp_cache[i];
    return 0;
}

static void send_arp_reply(const uint8_t* request) {
    uint8_t p[42];
    memcpy(p, request + 6, 6);
    memcpy(p + 6, status.mac, 6);
    *(uint16_t*)(p + 12) = bswap16(ETH_TYPE_ARP);
    *(uint16_t*)(p + 14) = bswap16(1);
    *(uint16_t*)(p + 16) = bswap16(ETH_TYPE_IPV4);
    p[18] = 6; p[19] = 4;
    *(uint16_t*)(p + 20) = bswap16(2);
    memcpy(p + 22, status.mac, 6);
    *(uint32_t*)(p + 28) = bswap32(LOCAL_IP);
    memcpy(p + 32, request + 22, 6);
    memcpy(p + 38, request + 28, 4);
    net_send_packet(p, sizeof(p));
}

static int send_arp_request(uint32_t target_ip) {
    uint8_t p[42];
    memset(p, 0, sizeof(p));
    for (int i = 0; i < 6; i++) p[i] = 0xFF;
    memcpy(p + 6, status.mac, 6);
    *(uint16_t*)(p + 12) = bswap16(ETH_TYPE_ARP);
    *(uint16_t*)(p + 14) = bswap16(1);
    *(uint16_t*)(p + 16) = bswap16(ETH_TYPE_IPV4);
    p[18] = 6; p[19] = 4;
    *(uint16_t*)(p + 20) = bswap16(1);
    memcpy(p + 22, status.mac, 6);
    *(uint32_t*)(p + 28) = bswap32(LOCAL_IP);
    *(uint32_t*)(p + 38) = bswap32(target_ip);
    return net_send_packet(p, sizeof(p));
}

int net_ping_ipv4(uint32_t ip) {
    if (status.driver == NET_DRIVER_NONE) return -1;
    net_poll();
    arp_entry_t* e = arp_lookup(ip);
    if (!e) {
        status.last_ping_ip = ip;
        status.last_ping_ok = 0;
        for (int attempt = 0; attempt < 3 && !e; attempt++) {
            if (send_arp_request(ip) != 0) return -1;
            for (uint32_t spin = 0; spin < PING_WAIT_SPINS; spin++) {
                net_poll();
                e = arp_lookup(ip);
                if (e) break;
            }
        }
        if (!e) return 0;
    }

    uint8_t p[14 + 20 + 8 + 16];
    memset(p, 0, sizeof(p));
    memcpy(p, e->mac, 6);
    memcpy(p + 6, status.mac, 6);
    *(uint16_t*)(p + 12) = bswap16(ETH_TYPE_IPV4);
    uint8_t* iphdr = p + 14;
    iphdr[0] = 0x45;
    *(uint16_t*)(iphdr + 2) = bswap16(20 + 8 + 16);
    iphdr[8] = 64;
    iphdr[9] = IP_PROTO_ICMP;
    *(uint32_t*)(iphdr + 12) = bswap32(LOCAL_IP);
    *(uint32_t*)(iphdr + 16) = bswap32(ip);
    *(uint16_t*)(iphdr + 10) = checksum(iphdr, 20);
    uint8_t* icmp = p + 14 + 20;
    icmp[0] = 8;
    *(uint16_t*)(icmp + 4) = bswap16(1);
    pending_ping_ip = ip;
    pending_ping_seq = ++icmp_seq;
    status.last_ping_ip = ip;
    status.last_ping_ok = 0;
    status.last_ping_seq = pending_ping_seq;
    *(uint16_t*)(icmp + 6) = bswap16(pending_ping_seq);
    memcpy(icmp + 8, "AO-OS-PING-0000", 16);
    *(uint16_t*)(icmp + 2) = checksum(icmp, 8 + 16);
    if (net_send_packet(p, sizeof(p)) != 0) return -1;
    for (uint32_t spin = 0; spin < PING_WAIT_SPINS * 3; spin++) {
        net_poll();
        if (status.last_ping_ok) return 1;
    }
    return 0;
}

static void send_icmp_echo_reply(const uint8_t* frame, uint16_t len) {
    if (len < 14 + 20 + 8) return;
    uint8_t reply[1514];
    uint16_t ip_len = bswap16(*(const uint16_t*)(frame + 16));
    if ((uint32_t)ip_len + 14 > len || (uint32_t)ip_len + 14 > sizeof(reply)) return;
    memcpy(reply, frame, ip_len + 14);
    memcpy(reply, frame + 6, 6);
    memcpy(reply + 6, status.mac, 6);
    uint8_t* ip = reply + 14;
    uint32_t src = bswap32(*(uint32_t*)(ip + 12));
    *(uint32_t*)(ip + 12) = bswap32(LOCAL_IP);
    *(uint32_t*)(ip + 16) = bswap32(src);
    *(uint16_t*)(ip + 10) = 0;
    *(uint16_t*)(ip + 10) = checksum(ip, (uint32_t)((ip[0] & 0x0F) * 4));
    uint8_t* icmp = ip + ((ip[0] & 0x0F) * 4);
    icmp[0] = 0;
    icmp[2] = 0; icmp[3] = 0;
    *(uint16_t*)(icmp + 2) = checksum(icmp, ip_len - (uint16_t)((ip[0] & 0x0F) * 4));
    net_send_packet(reply, (uint16_t)(ip_len + 14));
}

static void handle_arp(const uint8_t* frame, uint16_t len) {
    if (len < 42) return;
    uint16_t op = bswap16(*(const uint16_t*)(frame + 20));
    uint32_t spa = bswap32(*(const uint32_t*)(frame + 28));
    uint32_t tpa = bswap32(*(const uint32_t*)(frame + 38));
    arp_cache_put(spa, frame + 22);
    if (op == 1 && tpa == LOCAL_IP) send_arp_reply(frame);
}

/* Builds and sends one TCP segment for the single active connection, using
 * its current sequence-number state. Does NOT itself advance snd_nxt -
 * callers do that (SYN/FIN each consume one sequence number, data consumes
 * len bytes), since "did this send succeed" and "should the sequence
 * number move" are different questions a retry loop needs to ask
 * separately. */
static void send_tcp_segment(uint8_t flags, const void* payload, uint16_t payload_len) {
    /* Real TCP stacks (and apparently some NAT/relay middleboxes, like
     * QEMU SLIRP's guestfwd - see net_tcp_connect()'s comment) expect a
     * SYN to carry an MSS option; a bare 20-byte SYN with no options is
     * RFC-legal but unusual enough to get silently dropped by at least
     * one real-world peer encountered while verifying this. */
    uint8_t opts_len = (flags & TCP_FLAG_SYN) ? 4 : 0;
    uint16_t hdr_len = (uint16_t)(20 + opts_len);
    uint16_t tcp_len = (uint16_t)(hdr_len + payload_len);
    uint16_t ip_len = (uint16_t)(20 + tcp_len);
    uint8_t p[14 + 20 + 24 + 256];
    memset(p, 0, sizeof(p));
    memcpy(p, tcp_conn.remote_mac, 6);
    memcpy(p + 6, status.mac, 6);
    *(uint16_t*)(p + 12) = bswap16(ETH_TYPE_IPV4);

    uint8_t* iphdr = p + 14;
    iphdr[0] = 0x45;
    *(uint16_t*)(iphdr + 2) = bswap16(ip_len);
    iphdr[8] = 64;
    iphdr[9] = IP_PROTO_TCP;
    *(uint32_t*)(iphdr + 12) = bswap32(LOCAL_IP);
    *(uint32_t*)(iphdr + 16) = bswap32(tcp_conn.remote_ip);
    *(uint16_t*)(iphdr + 10) = checksum(iphdr, 20);

    uint8_t* tcp = iphdr + 20;
    *(uint16_t*)(tcp + 0) = bswap16(tcp_conn.local_port);
    *(uint16_t*)(tcp + 2) = bswap16(tcp_conn.remote_port);
    *(uint32_t*)(tcp + 4) = bswap32(tcp_conn.snd_nxt);
    *(uint32_t*)(tcp + 8) = bswap32((flags & TCP_FLAG_ACK) ? tcp_conn.rcv_nxt : 0);
    tcp[12] = (uint8_t)((hdr_len / 4) << 4);  /* data offset, in 32-bit words */
    tcp[13] = flags;
    *(uint16_t*)(tcp + 14) = bswap16(8192);  /* window */
    if (opts_len) {
        tcp[20] = 2; tcp[21] = 4;                 /* kind=MSS, length=4 */
        *(uint16_t*)(tcp + 22) = bswap16(1460);   /* MSS, matches a standard Ethernet MTU */
    }
    if (payload_len) memcpy(tcp + hdr_len, payload, payload_len);

    /* TCP's checksum covers a 12-byte pseudo-header that isn't part of the
     * segment on the wire - see checksum_accumulate()'s comment. */
    uint8_t pseudo[12];
    *(uint32_t*)(pseudo + 0) = bswap32(LOCAL_IP);
    *(uint32_t*)(pseudo + 4) = bswap32(tcp_conn.remote_ip);
    pseudo[8] = 0;
    pseudo[9] = IP_PROTO_TCP;
    *(uint16_t*)(pseudo + 10) = bswap16(tcp_len);
    uint32_t sum = checksum_accumulate(pseudo, 12, 0);
    sum = checksum_accumulate(tcp, tcp_len, sum);
    *(uint16_t*)(tcp + 16) = checksum_finish(sum);

    net_send_packet(p, (uint16_t)(14 + ip_len));
}

/* Drives tcp_conn's state machine for an incoming segment. Only handles
 * traffic for the one active connection - anything else is silently
 * ignored (no RST storm back to random probes, matching how this stack
 * doesn't bother with unsolicited-traffic replies elsewhere either). */
static void handle_tcp(const uint8_t* ip, uint8_t ihl, uint16_t total) {
    uint16_t tcp_len = (uint16_t)(total - ihl);
    if (tcp_len < 20) { status.dropped++; return; }

    const uint8_t* tcp = ip + ihl;
    uint8_t data_offset = (uint8_t)((tcp[12] >> 4) * 4);
    if (data_offset < 20 || data_offset > tcp_len) { status.dropped++; return; }

    uint32_t src_ip = bswap32(*(const uint32_t*)(ip + 12));
    uint32_t dst_ip = bswap32(*(const uint32_t*)(ip + 16));
    uint8_t pseudo[12];
    *(uint32_t*)(pseudo + 0) = bswap32(src_ip);
    *(uint32_t*)(pseudo + 4) = bswap32(dst_ip);
    pseudo[8] = 0;
    pseudo[9] = IP_PROTO_TCP;
    *(uint16_t*)(pseudo + 10) = bswap16(tcp_len);
    uint32_t sum = checksum_accumulate(pseudo, 12, 0);
    sum = checksum_accumulate(tcp, tcp_len, sum);
    if (checksum_finish(sum) != 0) { status.checksum_errors++; return; }

    if (tcp_conn.state == TCP_CLOSED) return;

    uint16_t src_port = bswap16(*(const uint16_t*)(tcp + 0));
    uint16_t dst_port = bswap16(*(const uint16_t*)(tcp + 2));
    if (dst_port != tcp_conn.local_port || src_port != tcp_conn.remote_port || src_ip != tcp_conn.remote_ip) return;

    uint32_t seg_seq = bswap32(*(const uint32_t*)(tcp + 4));
    uint32_t seg_ack = bswap32(*(const uint32_t*)(tcp + 8));
    uint8_t flags = tcp[13];

    if (flags & TCP_FLAG_RST) {
        tcp_conn.state = TCP_CLOSED;
        return;
    }

    switch (tcp_conn.state) {
    case TCP_SYN_SENT:
        if ((flags & TCP_FLAG_SYN) && (flags & TCP_FLAG_ACK) && seg_ack == tcp_conn.snd_nxt) {
            tcp_conn.rcv_nxt = seg_seq + 1;
            tcp_conn.state = TCP_ESTABLISHED;
            send_tcp_segment(TCP_FLAG_ACK, 0, 0);
        }
        break;

    case TCP_ESTABLISHED: {
        const uint8_t* payload = tcp + data_offset;
        uint16_t payload_len = (uint16_t)(tcp_len - data_offset);
        if (flags & TCP_FLAG_FIN) {
            if (seg_seq != tcp_conn.rcv_nxt) break;  /* out of order - v1 doesn't reassemble */
            tcp_conn.rcv_nxt = seg_seq + 1;
            send_tcp_segment(TCP_FLAG_ACK, 0, 0);
            /* v1 doesn't model a half-closed CLOSE_WAIT window where the
             * app could keep sending after the peer's FIN - reply with our
             * own FIN immediately instead. */
            send_tcp_segment((uint8_t)(TCP_FLAG_FIN | TCP_FLAG_ACK), 0, 0);
            tcp_conn.snd_nxt++;
            tcp_conn.state = TCP_FIN_WAIT_1;
        } else if (payload_len > 0 && seg_seq == tcp_conn.rcv_nxt) {
            uint32_t space = TCP_RX_BUF_SIZE - tcp_conn.rx_count;
            uint16_t copy_len = payload_len < space ? payload_len : (uint16_t)space;
            for (uint16_t i = 0; i < copy_len; i++) {
                tcp_conn.rx_buf[tcp_conn.rx_head] = payload[i];
                tcp_conn.rx_head = (tcp_conn.rx_head + 1) % TCP_RX_BUF_SIZE;
                tcp_conn.rx_count++;
            }
            /* Ack the whole segment even if our buffer couldn't hold all of
             * it - same class of limitation as "no reassembly": a slow
             * reader can lose data in v1, rather than the stack applying
             * real flow control via the window field. */
            tcp_conn.rcv_nxt = seg_seq + payload_len;
            send_tcp_segment(TCP_FLAG_ACK, 0, 0);
        }
        break;
    }

    case TCP_FIN_WAIT_1:
        if ((flags & TCP_FLAG_ACK) && seg_ack == tcp_conn.snd_nxt) tcp_conn.state = TCP_FIN_WAIT_2;
        if (flags & TCP_FLAG_FIN) {
            tcp_conn.rcv_nxt = seg_seq + 1;
            send_tcp_segment(TCP_FLAG_ACK, 0, 0);
            tcp_conn.state = TCP_TIME_WAIT;
        }
        break;

    case TCP_FIN_WAIT_2:
        if (flags & TCP_FLAG_FIN) {
            tcp_conn.rcv_nxt = seg_seq + 1;
            send_tcp_segment(TCP_FLAG_ACK, 0, 0);
            tcp_conn.state = TCP_TIME_WAIT;
        }
        break;

    default:
        break;
    }
}

static void handle_ipv4(const uint8_t* frame, uint16_t len) {
    if (len < 34) return;
    const uint8_t* ip = frame + 14;
    uint8_t ihl = (uint8_t)((ip[0] & 0x0F) * 4);
    if (ihl < 20 || len < 14 + ihl) return;
    uint16_t total = bswap16(*(const uint16_t*)(ip + 2));
    /* total is the attacker-controlled IP total-length field. Without this
     * check, a packet with total < ihl makes `total - ihl` below underflow
     * as uint16_t to ~65526, and checksum() has no bounds checking of its
     * own - it would read ~64KB past the 1600-byte frame buffer in
     * net_poll(). One malformed packet, no auth, crashes the kernel. */
    if (total < ihl) { status.dropped++; return; }
    if (14 + total > len) { status.dropped++; return; }
    if (checksum(ip, ihl) != 0) { status.checksum_errors++; return; }
    uint32_t src = bswap32(*(const uint32_t*)(ip + 12));
    uint32_t dst = bswap32(*(const uint32_t*)(ip + 16));
    if (dst != LOCAL_IP) return;
    arp_cache_put(src, frame + 6);
    if (ip[9] == IP_PROTO_ICMP) {
        const uint8_t* icmp = ip + ihl;
        uint16_t icmp_len = total - ihl;
        if (icmp_len < 8) { status.dropped++; return; }
        if (checksum(icmp, icmp_len) != 0) { status.checksum_errors++; return; }
        if (icmp[0] == 8) {
            send_icmp_echo_reply(frame, len);
        } else if (icmp[0] == 0) {
            uint16_t seq = bswap16(*(const uint16_t*)(icmp + 6));
            if (src == pending_ping_ip && seq == pending_ping_seq) status.last_ping_ok = 1;
        }
    } else if (ip[9] == IP_PROTO_UDP) {
        const uint8_t* udp = ip + ihl;
        uint16_t udp_len = total - ihl;
        if (udp_len < 8) { status.dropped++; return; }
        last_udp.src_ip = src;
        last_udp.src_port = bswap16(*(const uint16_t*)udp);
        last_udp.dst_port = bswap16(*(const uint16_t*)(udp + 2));
        last_udp.len = udp_len - 8;
        if (last_udp.len > sizeof(last_udp.data) - 1) last_udp.len = sizeof(last_udp.data) - 1;
        memcpy(last_udp.data, udp + 8, last_udp.len);
        last_udp.data[last_udp.len] = '\0';
        last_udp.valid = 1;
    } else if (ip[9] == IP_PROTO_TCP) {
        handle_tcp(ip, ihl, total);
    }
}

int net_poll(void) {
    uint8_t frame[1600];
    uint16_t len = 0;
    int handled = 0;
    for (int i = 0; i < 8; i++) {
        int r = net_receive_packet(frame, &len);
        if (r <= 0 || len < 14) break;
        uint16_t type = bswap16(*(uint16_t*)(frame + 12));
        if (type == ETH_TYPE_ARP) handle_arp(frame, len);
        else if (type == ETH_TYPE_IPV4) handle_ipv4(frame, len);
        else status.dropped++;
        handled++;
    }
    return handled;
}

int net_format_arp_cache(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    append_str(buffer, &pos, max_size, "IP MAC\n");
    for (int i = 0; i < 8; i++) {
        if (!arp_cache[i].valid) continue;
        append_ip(buffer, &pos, max_size, arp_cache[i].ip);
        append_str(buffer, &pos, max_size, " ");
        append_mac(buffer, &pos, max_size, arp_cache[i].mac);
        append_str(buffer, &pos, max_size, " age=");
        append_u32(buffer, &pos, max_size, (uint32_t)(timer_get_ticks() - arp_cache[i].updated));
        append_str(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

int net_format_device_stats(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    append_str(buffer, &pos, max_size, "iface driver rx tx irq rxerr drop csum mac\n");
    append_str(buffer, &pos, max_size, "eth0 ");
    append_str(buffer, &pos, max_size, net_driver_name(status.driver));
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.packets_rx);
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.packets_tx);
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.irq_count);
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.rx_errors);
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.dropped);
    append_str(buffer, &pos, max_size, " ");
    append_u32(buffer, &pos, max_size, status.checksum_errors);
    append_str(buffer, &pos, max_size, " ");
    append_mac(buffer, &pos, max_size, status.mac);
    append_str(buffer, &pos, max_size, "\n");
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

int net_send_udp(uint32_t ip, uint16_t port, const char* data, uint16_t len) {
    if (!data || len > 256 || status.driver == NET_DRIVER_NONE) return -1;
    net_poll();
    arp_entry_t* e = arp_lookup(ip);
    if (!e) {
        if (send_arp_request(ip) != 0) return -1;
        for (uint32_t spin = 0; spin < PING_WAIT_SPINS; spin++) {
            net_poll();
            e = arp_lookup(ip);
            if (e) break;
        }
    }
    if (!e) return 0;
    uint16_t udp_len = (uint16_t)(8 + len);
    uint16_t ip_len = (uint16_t)(20 + udp_len);
    uint8_t p[14 + 20 + 8 + 256];
    memset(p, 0, sizeof(p));
    memcpy(p, e->mac, 6);
    memcpy(p + 6, status.mac, 6);
    *(uint16_t*)(p + 12) = bswap16(ETH_TYPE_IPV4);
    uint8_t* iphdr = p + 14;
    iphdr[0] = 0x45;
    *(uint16_t*)(iphdr + 2) = bswap16(ip_len);
    iphdr[8] = 64;
    iphdr[9] = IP_PROTO_UDP;
    *(uint32_t*)(iphdr + 12) = bswap32(LOCAL_IP);
    *(uint32_t*)(iphdr + 16) = bswap32(ip);
    *(uint16_t*)(iphdr + 10) = checksum(iphdr, 20);
    uint8_t* udp = iphdr + 20;
    *(uint16_t*)(udp + 0) = bswap16(49152);
    *(uint16_t*)(udp + 2) = bswap16(port);
    *(uint16_t*)(udp + 4) = bswap16(udp_len);
    memcpy(udp + 8, data, len);
    return net_send_packet(p, (uint16_t)(14 + ip_len));
}

int net_format_udp(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    if (!last_udp.valid) {
        append_str(buffer, &pos, max_size, "no udp packets\n");
    } else {
        append_str(buffer, &pos, max_size, "src=");
        append_ip(buffer, &pos, max_size, last_udp.src_ip);
        append_str(buffer, &pos, max_size, ":");
        append_u32(buffer, &pos, max_size, last_udp.src_port);
        append_str(buffer, &pos, max_size, " dst=");
        append_u32(buffer, &pos, max_size, last_udp.dst_port);
        append_str(buffer, &pos, max_size, " data=");
        append_str(buffer, &pos, max_size, last_udp.data);
        append_str(buffer, &pos, max_size, "\n");
    }
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

#define TCP_PORT_BASE 50000

int net_tcp_connect(uint32_t ip, uint16_t port) {
    if (status.driver == NET_DRIVER_NONE) return -1;
    net_poll();
    arp_entry_t* e = arp_lookup(ip);
    if (!e) {
        for (int attempt = 0; attempt < 3 && !e; attempt++) {
            if (send_arp_request(ip) != 0) return -1;
            /* Observed slower than net_ping_ipv4()/net_send_udp()'s
             * original budget while verifying this against a real NIC for
             * the first time (see the Makefile's new -netdev/-device
             * flags) - bumped out of caution alongside the SYN-ACK wait
             * below, same reasoning. */
            for (uint32_t spin = 0; spin < PING_WAIT_SPINS * 15; spin++) {
                net_poll();
                e = arp_lookup(ip);
                if (e) break;
            }
        }
        if (!e) { klog_warn("tcp-connect: ARP did not resolve"); return 0; }
    }

    static uint16_t next_port = TCP_PORT_BASE;
    memset(&tcp_conn, 0, sizeof(tcp_conn));
    tcp_conn.local_port = next_port++;
    if (next_port < TCP_PORT_BASE) next_port = TCP_PORT_BASE;  /* wrapped past 65535 */
    tcp_conn.remote_ip = ip;
    tcp_conn.remote_port = port;
    memcpy(tcp_conn.remote_mac, e->mac, 6);
    tcp_conn.state = TCP_SYN_SENT;

    /* Not cryptographically random, just varies run to run - acceptable
     * for a trusted lab/QEMU link; this isn't an internet-facing stack
     * where ISN predictability is a real attack surface. */
    uint32_t isn = (uint32_t)timer_get_ticks() * 65537u + 1u;

    /* A SYN-ACK over a real link (especially a host-relayed/NAT'd one, e.g.
     * QEMU SLIRP's guestfwd proxying to an actual backend process on the
     * host) can take noticeably longer to come back than an ARP reply or
     * an ICMP echo on the same LAN segment - PING_WAIT_SPINS alone proved
     * too short against a real guestfwd target while verifying this. */
    for (int attempt = 0; attempt < 3; attempt++) {
        tcp_conn.snd_nxt = isn;                  /* SYN always carries the original ISN, even on retry */
        send_tcp_segment(TCP_FLAG_SYN, 0, 0);
        tcp_conn.snd_nxt = isn + 1;              /* SYN consumes one sequence number */
        for (uint32_t spin = 0; spin < PING_WAIT_SPINS * 15; spin++) {
            net_poll();
            if (tcp_conn.state == TCP_ESTABLISHED) return 1;
        }
    }
    klog_warn("tcp-connect: no SYN-ACK received");
    tcp_conn.state = TCP_CLOSED;
    return 0;
}

int net_tcp_send(const char* data, uint16_t len) {
    if (!data || len == 0 || len > 256) return -1;
    if (tcp_conn.state != TCP_ESTABLISHED) return -1;
    send_tcp_segment((uint8_t)(TCP_FLAG_PSH | TCP_FLAG_ACK), data, len);
    tcp_conn.snd_nxt += len;
    return (int)len;
}

int net_tcp_recv(char* buf, uint32_t max) {
    if (!buf || max == 0) return -1;
    net_poll();
    uint32_t n = 0;
    while (n < max - 1 && tcp_conn.rx_count > 0) {
        buf[n++] = (char)tcp_conn.rx_buf[tcp_conn.rx_tail];
        tcp_conn.rx_tail = (tcp_conn.rx_tail + 1) % TCP_RX_BUF_SIZE;
        tcp_conn.rx_count--;
    }
    buf[n] = '\0';
    return (int)n;
}

void net_tcp_close(void) {
    if (tcp_conn.state != TCP_ESTABLISHED) {
        tcp_conn.state = TCP_CLOSED;
        return;
    }
    send_tcp_segment((uint8_t)(TCP_FLAG_FIN | TCP_FLAG_ACK), 0, 0);
    tcp_conn.snd_nxt++;
    tcp_conn.state = TCP_FIN_WAIT_1;
    for (uint32_t spin = 0; spin < PING_WAIT_SPINS; spin++) {
        net_poll();
        if (tcp_conn.state == TCP_TIME_WAIT) break;
    }
    tcp_conn.state = TCP_CLOSED;
}

static const char* tcp_state_name(tcp_state_t s) {
    switch (s) {
        case TCP_CLOSED: return "CLOSED";
        case TCP_SYN_SENT: return "SYN_SENT";
        case TCP_ESTABLISHED: return "ESTABLISHED";
        case TCP_FIN_WAIT_1: return "FIN_WAIT_1";
        case TCP_FIN_WAIT_2: return "FIN_WAIT_2";
        case TCP_TIME_WAIT: return "TIME_WAIT";
        default: return "UNKNOWN";
    }
}

int net_format_tcp_status(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    append_str(buffer, &pos, max_size, "state=");
    append_str(buffer, &pos, max_size, tcp_state_name(tcp_conn.state));
    if (tcp_conn.state != TCP_CLOSED) {
        append_str(buffer, &pos, max_size, " local_port=");
        append_u32(buffer, &pos, max_size, tcp_conn.local_port);
        append_str(buffer, &pos, max_size, " remote=");
        append_ip(buffer, &pos, max_size, tcp_conn.remote_ip);
        append_str(buffer, &pos, max_size, ":");
        append_u32(buffer, &pos, max_size, tcp_conn.remote_port);
        append_str(buffer, &pos, max_size, " buffered=");
        append_u32(buffer, &pos, max_size, tcp_conn.rx_count);
    }
    append_str(buffer, &pos, max_size, "\n");
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}

uint32_t net_parse_ipv4(const char* s) {
    uint32_t parts[4] = {0,0,0,0};
    for (int i = 0; i < 4; i++) {
        if (!*s) return 0;
        while (*s >= '0' && *s <= '9') {
            parts[i] = parts[i] * 10 + (uint32_t)(*s - '0');
            if (parts[i] > 255) return 0;
            s++;
        }
        if (i < 3) { if (*s != '.') return 0; s++; }
    }
    return (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
}
