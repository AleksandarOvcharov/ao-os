#ifndef NET_H
#define NET_H

#include <stdint.h>

/* The lock of the whole network (kernel/net/core/lock.c): connections, sockets, caches, the card. One may take it again.
 * Interrupts are off with it, so it is not for waiting; and not for what takes long, such as encryption. */
#ifdef NET_HOST_TEST
static inline uint64_t net_lock(void) { return 0; }
static inline void net_unlock(uint64_t flags) { (void)flags; }
#else
uint64_t net_lock(void);
void net_unlock(uint64_t flags);
#endif

typedef enum {
    NET_DRIVER_NONE = 0,
    NET_DRIVER_NE2000,
    NET_DRIVER_VIRTIO
} net_driver_t;

typedef struct {
    int initialized;
    net_driver_t driver;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t bus;
    uint8_t slot;
    uint8_t function;
    uint8_t irq;
    uint32_t packets_rx;
    uint32_t packets_tx;
    uint32_t rx_errors;
    uint32_t dropped;
    uint32_t checksum_errors;
    uint32_t irq_count;
    uint32_t arp_entries;
    int last_ping_ok;
    uint16_t last_ping_seq;
    uint32_t io_base;
    uint8_t mac[6];
} net_status_t;

/* An address of either kind, in network byte order. An IPv4 one is ::ffff:a.b.c.d. */
typedef struct { uint8_t b[16]; } net_addr_t;
#define NET_ADDR_TEXT 46            /* the longest one written out, with its end */

/* The addresses of a host, the one to try first in front. */
typedef struct {
    net_addr_t a[2];
    int n;
} net_host_t;

net_addr_t net_v4(uint32_t ip);
uint32_t net_to_v4(net_addr_t a);   /* 0 = it is an IPv6 address */
/* "10.0.2.2", "fe80::1" or "[fe80::1]". 1 = it is one. */
int net_parse_addr(const char* s, net_addr_t* out);
void net_addr_text(net_addr_t a, char out[NET_ADDR_TEXT]);

/* Current IPv4 configuration (filled by DHCP, or the QEMU user-net defaults
 * when no DHCP server answers). All addresses are host byte order. */
typedef struct {
    uint32_t ip;
    uint32_t mask;
    uint32_t gateway;
    uint32_t dns;
    int dhcp;        /* 1 if the lease came from a DHCP server */
    int guessed;     /* 1 if nobody gave it: there is no DHCP server, and no setting */
    int configured;  /* 1 once ip is valid */
    uint32_t lease_left;  /* seconds of DHCP lease remaining, 0xFFFFFFFF = infinite */
} net_config_t;

#define NET6_ADDRS   4
#define NET6_FOREVER 0xFFFFFFFFu

enum { NET6_FREE = 0, NET6_TRYING, NET6_READY };    /* TRYING: asking whether someone else has it */

/* Current IPv6 configuration: what routers announce. Times are the seconds left. */
typedef struct {
    struct {
        net_addr_t ip;
        uint8_t state;
        uint8_t asked;
        uint8_t on_link;             /* the rest of its /64 can be reached directly */
        uint32_t preferred, valid;
    } addr[NET6_ADDRS];              /* the first is the link-local one */
    net_addr_t router, dns;
    uint32_t router_left, dns_left;  /* 0 = there is none */
} net_config6_t;

void net_init(void);
const net_config_t* net_get_config(void);
const net_config6_t* net_get_config6(void);
const net_status_t* net_get_status(void);
const char* net_driver_name(net_driver_t driver);
void net_irq_handler(uint64_t irq);
int net_send_packet(const uint8_t* data, uint16_t len);
int net_receive_packet(uint8_t* data, uint16_t* len);
int net_poll(void);
int net_send_udp(net_addr_t ip, uint16_t port, const char* data, uint16_t len);
uint32_t net_parse_ipv4(const char* s);
int net_format_arp_cache(char* buffer, uint32_t* size, uint32_t max_size);
int net_format_device_stats(char* buffer, uint32_t* size, uint32_t max_size);
int net_format_udp(char* buffer, uint32_t* size, uint32_t max_size);

/* Single-connection, client-only (active open) TCP - see the tcp_conn_t
 * comment in net.c for exactly what this does and doesn't support.
 * Returns: connect 1/0/-1 = connected/timed out or ARP unresolved/no NIC
 * or TX error. send returns bytes
 * sent or -1 (not ESTABLISHED, or len is 0/too large). recv always
 * succeeds if given a buffer, filling in whatever has arrived (possibly
 * nothing) and NUL-terminating. */
int net_tcp_connect(net_host_t* to, uint16_t port);
int net_tcp_send(const char* data, uint16_t len);
int net_tcp_recv(char* buf, uint32_t max);
void net_tcp_close(void);
int net_format_tcp_status(char* buffer, uint32_t* size, uint32_t max_size);

/* ── DHCP / DNS / ICMP ───────────────────────────────────────────────── */
/* Keeps the DHCP lease and the IPv6 addresses alive; the scheduler calls it on every timer tick. */
void net_tick(void);
/* 1 = lease acquired, 0 = no server answered, -1 = no NIC. */
int net_dhcp_start(void);
/* Accepts an address or a hostname. 1 = ok, 0 = failed/NXDOMAIN, -1 = no NIC. */
int net_dns_resolve(const char* name, net_host_t* out);
/* The same on behalf of a process. */
int net_dns_resolve_for(const char* name, net_host_t* out, uint64_t owner);
/* Frees everything the network stack holds for a process. graceful = 0 never
 * waits (connections are reset). */
void net_release_owner(uint64_t owner, int graceful);
/* ── UDP sockets of processes (datagrams of up to NET_UDP_MAX bytes) ─── */
#define NET_UDP_MAX 1472            /* to an IPv6 address: 1232 */
/* port 0 picks a free one. A socket number, NET_TCP_ERR_IN_USE, _NO_SLOT or _NO_NIC. */
int  net_udp_open(uint16_t port, uint64_t owner);
int  net_udp_owned(int sock, uint64_t owner);
void net_udp_close(int sock);
/* 0, or -1 (also when the next hop does not answer). */
int  net_udp_sendto(int sock, net_addr_t ip, uint16_t port, const void* data, uint16_t len);
/* Bytes received, 0 = nothing within timeout_ticks, -1 = no such socket. */
int  net_udp_recvfrom(int sock, void* buf, uint16_t max, net_addr_t* ip, uint16_t* port,
                      uint32_t timeout_ticks);

int  net_udp_ready(int sock);       /* NET_READY_* */

/* Pings ip: 1 = answered (round-trip time in milliseconds), 0 = no answer, -1 = no NIC. */
int net_ping_rtt(net_addr_t ip, uint32_t* rtt_ms);

/* ── Multi-connection TCP (handles) ──────────────────────────────────── */
#define NET_TCP_ERR_NO_NIC    (-1)
#define NET_TCP_ERR_NO_SLOT   (-2)
#define NET_TCP_ERR_ROUTE     (-3)  /* no way there, or the next hop does not answer */
#define NET_TCP_ERR_TIMEOUT   (-4)
#define NET_TCP_ERR_REFUSED   (-5)
#define NET_TCP_ERR_IN_USE    (-6)  /* someone already listens there */
#define NET_TCP_ERR_DENIED    (-7)  /* by the firewall */

/* Tries the addresses in turn and leaves the one that answered in to->a[0]. A handle >= 0 or NET_TCP_ERR_*. */
int  net_tcp_open(net_host_t* to, uint16_t port);
/* Blocking, segmented, retransmitting write. Returns bytes written or -1. */
int  net_tcp_write(int h, const void* data, uint32_t len);
/* >0 bytes read, 0 = nothing arrived within timeout_ticks, -1 = peer closed
 * and the buffer is drained (or the connection was reset). */
int  net_tcp_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks);
/* Closes: what is queued still goes out. Never waits; the handle is gone at once. */
void net_tcp_release(int h);

/* The same without waiting. */
#define NET_READY_IN   1
#define NET_READY_OUT  2
#define NET_READY_ERR  4
/* A handle that is still connecting: NET_READY_OUT follows, or NET_READY_ERR. */
int  net_tcp_start(net_addr_t ip, uint16_t port, uint64_t owner);
/* How many of the bytes are taken; they are sent by themselves. 0 = no room yet, -1 = not connected. */
int  net_tcp_queue(int h, const void* data, uint32_t len);
int  net_tcp_ready(int h);                                  /* NET_READY_* */
int  net_tcp_listener_ready(int listener);

/* Connections and listeners made for a process carry its pid as owner. */
int  net_tcp_open_for(net_host_t* to, uint16_t port, uint64_t owner);
int  net_tcp_listen(uint16_t port, uint64_t owner);          /* listener >= 0 or NET_TCP_ERR_* */
/* A connection handle, NET_TCP_ERR_TIMEOUT, or -1. timeout_ticks 0 = wait forever; see net_tcp_listener_ready. */
int  net_tcp_accept(int listener, uint32_t timeout_ticks);
void net_tcp_unlisten(int listener);
int  net_tcp_owned(int h, uint64_t owner);
int  net_tcp_listener_owned(int listener, uint64_t owner);
/* graceful = 0 only sends RST and never waits. */
void net_tcp_release_owner(uint64_t owner, int graceful);

/* ── HTTP/1.1 client ─────────────────────────────────────────────────── */
typedef void (*net_http_sink_t)(void* ctx, const uint8_t* data, uint32_t len);

#define NET_HTTP_ERR_URL       (-1)
#define NET_HTTP_ERR_TLS       (-2)  /* https failed; tls_error() says why */
#define NET_HTTP_ERR_DNS       (-3)
#define NET_HTTP_ERR_CONNECT   (-4)
#define NET_HTTP_ERR_SEND      (-5)
#define NET_HTTP_ERR_TIMEOUT   (-6)
#define NET_HTTP_ERR_PROTOCOL  (-7)
#define NET_HTTP_ERR_REDIRECTS (-8)
#define NET_HTTP_ERR_TRUNCATED (-9)  /* connection closed before the full body arrived */

typedef struct {
    int status;                /* HTTP status code of the final response */
    int32_t content_length;    /* -1 if unknown/chunked */
    uint32_t body_bytes;       /* bytes delivered to the sink */
    net_addr_t server;
    char final_url[160];       /* after following redirects */
} net_http_result_t;

/* GET url (http:// or https://host[:port]/path; without a scheme: http). Follows up to 4
 * redirects. Body bytes are passed to sink (chunked encoding is decoded).
 * Returns the final HTTP status (>= 100) or a NET_HTTP_ERR_* code. */
int net_http_get(const char* url, net_http_sink_t sink, void* ctx, net_http_result_t* res);

#endif
