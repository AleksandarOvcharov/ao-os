#ifndef AO_NET_H
#define AO_NET_H

/* TCP, UDP and TLS */

#include "ao/base.h"

// Network (TCP). Sockets are closed automatically when the program ends.
#define AO_NET_ERR      (-1)
#define AO_NET_TIMEOUT  (-2)    /* nothing happened within the time: 10 s for ao_recv, unless ao_sock_option says otherwise */

/* How long the calls wait on this socket, in ticks (100 per second): 0 = never, AO_FOREVER. 0 = ok.
 * AO_RECV_TIMEOUT: ao_recv, ao_recv_from, and ao_accept if it is called with 0. AO_NET_TIMEOUT when it is over.
 * AO_SEND_TIMEOUT: ao_send, then returns how many bytes the socket took; it sends them by itself, also after ao_sockclose.
 *                  With AO_FOREVER, as it is at first, it waits until the peer has all of them. TLS always does. */
static inline int ao_sock_option(int sock, int option, uint32_t value) {
    return syscall(SYS_SOCKOPTION, (uint64_t)sock, (uint64_t)option, value);
}

/* No call waits on this socket any more: ao_poll does. */
static inline int ao_nonblocking(int sock) {
    return ao_sock_option(sock, AO_RECV_TIMEOUT, 0) | ao_sock_option(sock, AO_SEND_TIMEOUT, 0);
}

/* Waits until one of n sockets (up to AO_POLL_MAX) can do what .want asks: AO_POLL_IN = something to receive or to
 * accept, or the peer closed; AO_POLL_OUT = room to send, or connected. .ready says what it is, with AO_POLL_ERR (always
 * wanted) for a connection that broke or did not come about, or a wrong socket. A negative .sock is skipped. Returns how many are ready, 0 = none within
 * the time or a signal came, or AO_NET_ERR. timeout_ticks 0 = only look. */
static inline int ao_poll(ao_poll_t* list, int n, uint32_t timeout_ticks) {
    return syscall(SYS_POLL, (uintptr_t)list, (uint64_t)n, timeout_ticks);
}

/* A TCP connection to a name or an address, over IPv6 or IPv4, whichever works. A socket, or a negative error. */
static inline int ao_connect_host(const char* host, uint16_t port) {
    return syscall(SYS_CONNECTHOST, (uintptr_t)host, port, 0);
}

/* An address of either kind, in network byte order; an IPv4 one is ::ffff:a.b.c.d. */
typedef struct { uint8_t b[16]; } ao_addr_t;

/* Like ao_connect, but does not wait: ao_poll says AO_POLL_OUT when it is connected, AO_POLL_ERR if it will not be. */
static inline int ao_connect_start(const ao_addr_t* to, uint16_t port) {
    return syscall(SYS_CONNECTSTART, (uintptr_t)to, port, 0);
}

/* The addresses of a name, the better one first: how many (1 or 2), or AO_NET_ERR. */
static inline int ao_lookup(const char* name, ao_addr_t out[2]) {
    return syscall(SYS_LOOKUP, (uintptr_t)name, (uintptr_t)out, 0);
}

/* IPv4 address of a name or a dotted quad. 0 = ok. */
static inline int ao_resolve(const char* name, uint32_t* ip) {
    return syscall(SYS_RESOLVE, (uintptr_t)name, (uintptr_t)ip, 0);
}

/* A socket, or a negative error. */
static inline int ao_connect(uint32_t ip, uint16_t port) {
    return syscall(SYS_CONNECT, ip, port, 0);
}

static inline int ao_listen(uint16_t port) {
    return syscall(SYS_LISTEN, port, 0, 0);
}

/* The next connection on a listening socket. timeout_ticks (100 per second)
 * 0 = wait forever. */
static inline int ao_accept(int sock, uint32_t timeout_ticks) {
    return syscall(SYS_ACCEPT, (uint64_t)sock, timeout_ticks, 0);
}

/* Waits until the peer has acknowledged the data (see AO_SEND_TIMEOUT); returns the bytes sent. */
static inline int ao_send(int sock, const void* data, uint32_t len) {
    return syscall(SYS_SEND, (uint64_t)sock, (uintptr_t)data, len);
}

/* >0 bytes received, 0 = the peer closed, negative = error or timeout. */
static inline int ao_recv(int sock, void* buf, uint32_t len) {
    return syscall(SYS_RECV, (uint64_t)sock, (uintptr_t)buf, len);
}

static inline int ao_sockclose(int sock) {
    return syscall(SYS_SOCKCLOSE, (uint64_t)sock, 0, 0);
}

// UDP. Datagrams of up to 1472 bytes, to an IPv6 address up to 1232.
typedef struct {
    ao_addr_t addr;
    uint16_t port;
    uint16_t len;           // bytes to send, or the room in data
    uint32_t unused;
    void* data;
} ao_udp_to_t;

/* Like ao_sendto and ao_recvfrom below, for both kinds of address. */
static inline int ao_send_to(int sock, const ao_addr_t* to, uint16_t port, const void* data, uint16_t len) {
    ao_udp_to_t msg = { *to, port, len, 0, (void*)data };
    return syscall(SYS_SENDTOADDR, (uint64_t)sock, (uintptr_t)&msg, 0);
}

static inline int ao_recv_from(int sock, void* buf, uint16_t max, ao_addr_t* from, uint16_t* port) {
    ao_udp_to_t msg = { .len = max, .data = buf };
    int n = syscall(SYS_RECVFROMADDR, (uint64_t)sock, (uintptr_t)&msg, 0);
    if (n > 0) { *from = msg.addr; *port = msg.port; }
    return n;
}

typedef struct {
    uint32_t ip;
    uint16_t port;
    uint16_t len;           // bytes to send, or the room in data
    void* data;
} ao_udp_msg_t;

/* A socket bound to port (0 = any free one), or a negative error. */
static inline int ao_udp_open(uint16_t port) {
    return syscall(SYS_UDPOPEN, port, 0, 0);
}

static inline int ao_sendto(int sock, uint32_t ip, uint16_t port, const void* data, uint16_t len) {
    ao_udp_msg_t msg = { ip, port, len, (void*)data };
    return syscall(SYS_SENDTO, (uint64_t)sock, (uintptr_t)&msg, 0);
}

/* Bytes received and who sent them (ip 0: over IPv6), AO_NET_TIMEOUT, or AO_NET_ERR. */
static inline int ao_recvfrom(int sock, void* buf, uint16_t max, uint32_t* ip, uint16_t* port) {
    ao_udp_msg_t msg = { 0, 0, max, buf };
    int n = syscall(SYS_RECVFROM, (uint64_t)sock, (uintptr_t)&msg, 0);
    if (n > 0 && ip) *ip = msg.ip;
    if (n > 0 && port) *port = msg.port;
    return n;
}

/* TLS 1.3 / 1.2 with the certificate checked. The socket works with ao_send,
 * ao_recv and ao_sockclose. At most 16 TLS connections exist, system wide. */
static inline int ao_tls_connect(const char* host, uint16_t port) {
    return syscall(SYS_TLSCONNECT, (uintptr_t)host, port, 0);
}

static inline int ao_tls_error(char* buf, uint32_t len) {
    return syscall(SYS_TLSERROR, (uintptr_t)buf, len, 0);
}

#endif
