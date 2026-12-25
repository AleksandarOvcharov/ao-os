#ifndef NET_INTERNAL_H
#define NET_INTERNAL_H

/* Private interfaces shared between the kernel/net/ subsystems.
 * Nothing outside kernel/net/ should include this - use net.h instead.
 *
 *   net_util.c  byte order, checksums, string formatting helpers
 *   addr.c      addresses of both kinds
 *   neighbour.c cache of hardware addresses + resolution
 *   arp.c       ARP messages
 *   route.c     IPv4 or IPv6
 *   ip.c        IPv4 send (routing via gateway) / receive dispatch
 *   icmp.c      echo request/reply, ping
 *   ip6/        IPv6
 *   udp.c       UDP sockets
 *   dhcp.c      DHCP client
 *   dns.c       DNS resolver (+ cache)
 *   tcp.c       TCP (multi-connection client, retransmit, flow control)
 *   http.c      HTTP/1.1 GET client (chunked, redirects)
 *   firewall/   what may come in and go out
 *   config/     the user's settings
 *   lines.c     reading the settings files of these two
 *   net.c       init, poll loop, status/formatting
 */

#include <stdint.h>
#include "net.h"
#include "pci.h"
#include "timer.h"

#define ETH_TYPE_ARP  0x0806
#define ETH_TYPE_IPV4 0x0800
#define ETH_TYPE_IPV6 0x86DD
#define IP_PROTO_ICMP 1
#define IP_PROTO_TCP  6
#define IP_PROTO_UDP  17
#define IP_PROTO_ICMPV6 58

#define NET_MAX_FRAME 1514

/* ── Shared state ─────────────────────────────────────────────────────── */
extern net_status_t net_status;
extern net_config_t net_cfg;
extern net_config6_t net_cfg6;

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
/* Checksum over a TCP/UDP segment including the pseudo-header. */
uint16_t net_l4_csum(net_addr_t src, net_addr_t dst, uint8_t proto, const void* seg, uint16_t len);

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

/* ── addr.c ───────────────────────────────────────────────────────────── */
int  net_is_v4(net_addr_t a);
int  net_addr_eq(net_addr_t a, net_addr_t b);
int  net_addr_none(net_addr_t a);                /* "::", no address */
void net_append_addr(char* b, uint32_t* p, uint32_t max, net_addr_t a);
/* With the port: 1.2.3.4:80 or [::1]:80. */
void net_append_peer(char* b, uint32_t* p, uint32_t max, net_addr_t a, uint16_t port);

/* net_send_packet / net_receive_packet (net.h) live in drivers/net/nic.c,
 * which forwards to the card's driver (see nic.h). */

/* ── net.c ────────────────────────────────────────────────────────────── */
int net_in_poll(void);   /* true while the RX dispatch loop is running */

/* ── arp.c ────────────────────────────────────────────────────────────── */
void arp_input(const uint8_t* frame, uint16_t len);
void arp_learn(uint32_t ip, const uint8_t* mac);
void arp_send_announce(void);
int  arp_request(uint32_t ip);

/* ── neighbour.c ──────────────────────────────────────────────────────── */
void neigh_learn(net_addr_t ip, const uint8_t* mac);
/* Resolve the MAC for an on-link address. Blocks (polling) up to ~1.5 s unless
 * called from inside the RX loop, where it only consults the cache. */
int  neigh_resolve(net_addr_t ip, uint8_t mac_out[6]);
/* Non-blocking: 1 if ip is in the cache, otherwise sends a request and
 * returns 0. For callers that may not wait (timer interrupt). */
int  neigh_cached_or_request(net_addr_t ip);
int  neigh_cached(net_addr_t ip);

/* ── route.c ──────────────────────────────────────────────────────────── */
/* Our address for talking to dst. 0 = there is no way to dst. */
int  net_source(net_addr_t dst, net_addr_t* src);
net_addr_t net_next_hop(net_addr_t dst);
/* One packet of either kind. 0, -1 NIC error or too long, -2 unresolved next hop. */
int  net_transmit(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len);

/* ── lines.c ──────────────────────────────────────────────────────────── */
#define NET_WORD 48
/* The next word of *s; empty at the end. A longer one is cut: none that we know is so long. */
void net_word(const char** s, char out[NET_WORD]);
/* Digits up to `end`. -1 = it is no number, or more than most. */
int  net_number(const char* s, const char* end, int most);
/* Gives the lines of a file to take(), which says what is wrong with one; not the empty ones and those with #.
 * 0 (also without a file), the number of the line that is wrong, or -1: it cannot be read, or is longer than max - 1. */
int  net_read_lines(const char* path, char* text, int max, const char* (*take)(const char* line));

/* ── firewall/ ────────────────────────────────────────────────────────── */
enum { FW_TCP = 1, FW_UDP = 2, FW_PING = 4 };
#define FW_DHCP_PORT 68                          /* only the kernel has it, and without it there is no address */
/* 1 = allowed. port: ours for what comes in, theirs for what goes out; 0 for a ping. */
int  fw_in(int what, net_addr_t from, uint16_t port);
int  fw_out(int what, net_addr_t to, uint16_t port);
int  fw_out_udp(uint16_t port, net_addr_t to, uint16_t their_port);
int  fw_in_udp(uint16_t port, net_addr_t from, uint16_t their_port);     /* also if it answers one of ours */

/* ── ip.c ─────────────────────────────────────────────────────────────── */
int  ip_on_link(uint32_t ip);
uint32_t ip_next_hop(uint32_t dst);
/* Send one IPv4 datagram (payload <= 1480 bytes), routing via the gateway for
 * off-link destinations. 0 on success, -1 NIC error, -2 unresolved next hop. */
int  ip_send(uint32_t dst, uint8_t proto, const void* payload, uint16_t len);
/* Same but with explicit source IP and a broadcast destination MAC (DHCP). */
int  ip_send_broadcast(uint32_t src, uint8_t proto, const void* payload, uint16_t len);
void ip_input(const uint8_t* frame, uint16_t len);

/* ── ip6/ ─────────────────────────────────────────────────────────────── */
void ip6_start(void);
void ip6_stop(void);                             /* from now on there is no IPv6 */
void ip6_tick(void);                             /* TIMER_HZ times a second, must not wait */
void ip6_input(const uint8_t* frame, uint16_t len);
int  ip6_source(net_addr_t dst, net_addr_t* src);
net_addr_t ip6_next_hop(net_addr_t dst);
int  ip6_send(net_addr_t src, net_addr_t dst, uint8_t proto, const void* payload, uint16_t len);
int  nd_solicit(net_addr_t target, int probe);   /* probe: is the address, to be ours, taken? */

/* ── icmp.c ───────────────────────────────────────────────────────────── */
void icmp_answered(net_addr_t from, uint16_t seq);
void icmp_input(const uint8_t* ip, uint8_t ihl, uint16_t total);

/* ── udp.c ────────────────────────────────────────────────────────────── */
#define UDP_DGRAM_MAX 1472      /* what fits an Ethernet frame */
#define UDP6_SEND_MAX 1232      /* what every IPv6 path carries, 1280 bytes with the headers */
void udp_input(net_addr_t src, net_addr_t dst, const uint8_t* udp, uint16_t total);
int  udp_bind(uint16_t port);                 /* socket id or -1 */
void udp_unbind(int sock);
/* So that a process killed while it waits does not keep the socket. */
void udp_set_owner(int sock, uint64_t owner);
int  udp_owned(int sock, uint64_t owner);
void udp_release_owner(uint64_t owner);
/* Blocks up to timeout_ticks. Returns datagram length, 0 on timeout. */
int  udp_recv(int sock, void* buf, uint16_t max, net_addr_t* src, uint16_t* src_port,
              uint32_t timeout_ticks);
int  udp_waiting(int sock);                      /* datagrams that arrived */
int  udp_send_from(uint16_t sport, net_addr_t dst, uint16_t dport, const void* data, uint16_t len);
int  udp_send_broadcast(uint16_t sport, uint16_t dport, const void* data, uint16_t len);

/* ── dhcp/ ────────────────────────────────────────────────────────────── */
void dhcp_tick(void);
void dhcp_stop(void);                            /* no more renewing; the address is no longer DHCP's business */

/* ── dns/ ─────────────────────────────────────────────────────────────── */
void net_dns_forget(void);                       /* the answers that are remembered */

/* ── tcp.c ────────────────────────────────────────────────────────────── */
void tcp_tick(void);                             /* TIMER_HZ times a second, must not wait */
void tcp_input(net_addr_t src, net_addr_t dst, const uint8_t* tcp, uint16_t tcp_len);
/* A router says that segments from our port to dst do not get there. */
void tcp_unreachable(net_addr_t dst, uint16_t port, uint16_t dport, uint32_t seq);

#endif
