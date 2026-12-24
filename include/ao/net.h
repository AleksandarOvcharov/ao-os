#ifndef AO_NET_H
#define AO_NET_H

/* TCP, UDP and TLS */

#include "ao/base.h"

// Network (TCP). Sockets are closed automatically when the program ends.
#define AO_NET_ERR      (-1)
#define AO_NET_TIMEOUT  (-2)    /* ao_accept, or ao_recv after 10 s of silence */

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

/* Blocks until the peer has acknowledged the data; returns the bytes sent. */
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

// UDP. Datagrams of up to 1472 bytes.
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

/* Bytes received and who sent them, AO_NET_TIMEOUT after 10 s, or AO_NET_ERR. */
static inline int ao_recvfrom(int sock, void* buf, uint16_t max, uint32_t* ip, uint16_t* port) {
    ao_udp_msg_t msg = { 0, 0, max, buf };
    int n = syscall(SYS_RECVFROM, (uint64_t)sock, (uintptr_t)&msg, 0);
    if (n > 0 && ip) *ip = msg.ip;
    if (n > 0 && port) *port = msg.port;
    return n;
}

/* TLS 1.3 / 1.2 with the certificate checked. The socket works with ao_send,
 * ao_recv and ao_sockclose. At most 4 TLS connections exist, system wide. */
static inline int ao_tls_connect(const char* host, uint16_t port) {
    return syscall(SYS_TLSCONNECT, (uintptr_t)host, port, 0);
}

static inline int ao_tls_error(char* buf, uint32_t len) {
    return syscall(SYS_TLSERROR, (uintptr_t)buf, len, 0);
}

#endif
