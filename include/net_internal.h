#ifndef NET_INTERNAL_H
#define NET_INTERNAL_H

/* Private interfaces shared between the kernel/net/ subsystems.
 * Nothing outside kernel/net/ should include this - use net.h instead.
 *
 *   net_util.c  byte order, checksums, string formatting helpers
 *   arp.c       ARP cache + resolution
 *   ip.c        IPv4 send (routing via gateway) / receive dispatch
 *   icmp.c      echo request/reply, ping
 *   udp.c       UDP sockets
 *   dhcp.c      DHCP client
 *   dns.c       DNS resolver (+ cache)
 *   tcp.c       TCP (multi-connection client, retransmit, flow control)
 *   http.c      HTTP/1.1 GET client (chunked, redirects)
 *   net.c       init, poll loop, status/formatting
 */

#include <stdint.h>
#include "net.h"
#include "pci.h"
#include "timer.h"

#define ETH_TYPE_ARP  0x0806
#define ETH_TYPE_IPV4 0x0800
#define IP_PROTO_ICMP 1
#define IP_PROTO_TCP  6
#define IP_PROTO_UDP  17

#define NET_MAX_FRAME 1514

/* ── Shared state ─────────────────────────────────────────────────────── */
extern net_status_t net_status;
extern net_config_t net_cfg;

/* ── net_util.c ───────────────────────────────────────────────────────── */
static inline uint16_t net_bswap16(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }
static inline uint32_t net_bswap32(uint32_t v) {
    return ((v & 0x000000FFU) << 24) | ((v & 0x0000FF00U) << 8) |
           ((v & 0x00FF0000U) >> 8) | ((v & 0xFF000000U) >> 24);
}

/* A number in network byte order inside a message, at any address. */
uint16_t net_read16(const void* p);
uint32_t net_read32(const void* p);

/* One's-complement checksum, accumulate-then-finish so non-contiguous regions
 * (pseudo-headers) can be combined. net_csum_finish() returns the value
 * already in network byte order, ready for a native 16-bit store. */
uint32_t net_csum_acc(const void* data, uint32_t len, uint32_t sum);
uint16_t net_csum_finish(uint32_t sum);
uint16_t net_csum(const void* data, uint32_t len);
/* Checksum over a TCP/UDP segment including the IPv4 pseudo-header. */
uint16_t net_l4_csum(uint32_t src, uint32_t dst, uint8_t proto, const void* seg, uint16_t len);

/* Unpredictable 32-bit value (xorshift seeded from the TSC): used for DNS
 * transaction IDs / source ports, TCP ISNs, ephemeral ports and DHCP xids so
 * off-path attackers can't guess them. Not for cryptography. */
uint32_t net_rand32(void);

void net_append_str(char* b, uint32_t* p, uint32_t max, const char* s);
void net_append_u32(char* b, uint32_t* p, uint32_t max, uint32_t v);
void net_append_ip(char* b, uint32_t* p, uint32_t max, uint32_t ip);
void net_append_mac(char* b, uint32_t* p, uint32_t max, const uint8_t* mac);

#ifdef NET_HOST_TEST   /* unit tests run in user space: no cli/sti */
static inline uint64_t net_irq_save(void) { return 0; }
static inline void net_irq_restore(uint64_t flags) { (void)flags; }
#else
static inline uint64_t net_irq_save(void) {
    uint64_t flags;
    asm volatile("pushfq; cli; popq %0" : "=r"(flags) : : "memory");
    return flags;
}
static inline void net_irq_restore(uint64_t flags) {
    if (flags & 0x200) asm volatile("sti" : : : "memory");
}
#endif

/* Signed tick comparison that survives the 32-bit counter wrapping. */
static inline int net_time_before(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) < 0;
}

/* net_send_packet / net_receive_packet (net.h) live in drivers/net/nic.c,
 * which forwards to the card's driver (see nic.h). */

/* ── net.c ────────────────────────────────────────────────────────────── */
int net_in_poll(void);   /* true while the RX dispatch loop is running */

/* ── arp.c ────────────────────────────────────────────────────────────── */
void arp_input(const uint8_t* frame, uint16_t len);
void arp_learn(uint32_t ip, const uint8_t* mac);
/* Resolve the MAC for an on-link address. Blocks (polling) up to ~1.5 s unless
 * called from inside the RX loop, where it only consults the cache. */
int  arp_resolve(uint32_t ip, uint8_t mac_out[6]);
void arp_send_announce(void);
/* Non-blocking: 1 if ip is in the cache, otherwise sends a request and
 * returns 0. For callers that may not wait (timer interrupt). */
int  arp_cached_or_request(uint32_t ip);
int  arp_count(void);

/* ── ip.c ─────────────────────────────────────────────────────────────── */
int  ip_on_link(uint32_t ip);
uint32_t ip_next_hop(uint32_t dst);
/* Send one IPv4 datagram (payload <= 1480 bytes), routing via the gateway for
 * off-link destinations. 0 on success, -1 NIC error, -2 unresolved next hop. */
int  ip_send(uint32_t dst, uint8_t proto, const void* payload, uint16_t len);
/* Same but with explicit source IP and a broadcast destination MAC (DHCP). */
int  ip_send_broadcast(uint32_t src, uint8_t proto, const void* payload, uint16_t len);
void ip_input(const uint8_t* frame, uint16_t len);

/* ── icmp.c ───────────────────────────────────────────────────────────── */
void icmp_input(const uint8_t* ip, uint8_t ihl, uint16_t total);

/* ── udp.c ────────────────────────────────────────────────────────────── */
#define UDP_DGRAM_MAX 1472      /* what fits an Ethernet frame */
void udp_input(const uint8_t* ip, uint8_t ihl, uint16_t total);
int  udp_bind(uint16_t port);                 /* socket id or -1 */
void udp_unbind(int sock);
/* So that a process killed while it waits does not keep the socket. */
void udp_set_owner(int sock, uint64_t owner);
int  udp_owned(int sock, uint64_t owner);
void udp_release_owner(uint64_t owner);
/* Blocks up to timeout_ticks. Returns datagram length, 0 on timeout. */
int  udp_recv(int sock, void* buf, uint16_t max, uint32_t* src_ip, uint16_t* src_port,
              uint32_t timeout_ticks);
int  udp_send_from(uint16_t sport, uint32_t dst, uint16_t dport, const void* data, uint16_t len);
int  udp_send_broadcast(uint16_t sport, uint16_t dport, const void* data, uint16_t len);

/* ── tcp.c ────────────────────────────────────────────────────────────── */
void tcp_input(const uint8_t* ip, uint8_t ihl, uint16_t total);

#endif
