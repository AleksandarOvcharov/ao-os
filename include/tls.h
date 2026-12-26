#ifndef TLS_H
#define TLS_H

/* TLS 1.3 and 1.2 client with certificate verification (kernel/net/tls/).
 * Up to TLS_MAX_CONNS connections; handshakes take turns, data does not.
 * Every connection has an owner: a pid, or 0 for the kernel. A second connection
 * of one owner to the same host and port resumes the session if the server lets it. */

#include <stdint.h>
#include "net.h"

#define TLS_MAX_CONNS 16

/* The owner the stack sees for the TCP connection under a process's TLS
 * connection: not the pid, so the process cannot reach it as a plain socket. */
#define TLS_TCP_OWNER(pid) ((pid) ? (pid) | (1ULL << 63) : 0)

/* Connects (net_tcp_open) and performs the handshake, checking that the server's
 * certificate chains to a built-in root and is valid for host right now.
 * A handle >= 0, or -1 - tls_error() says why. */
int tls_open(const char* host, net_host_t* to, uint16_t port);
/* 0 when everything was sent, -1 on error. */
int tls_write(int h, const void* data, uint32_t len);
/* >0 bytes read, 0 = nothing within timeout_ticks, -1 = the server closed the
 * connection properly, -2 = error or the connection was cut off. */
int tls_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks);
int tls_ready(int h);           /* NET_READY_*; the data may turn out to be no more than a part of a record */
void tls_close(int h);
/* Why the kernel's last call failed. */
const char* tls_error(void);

/* The same for processes. */
int tls_open_for(const char* host, net_host_t* to, uint16_t port, uint64_t owner);
int tls_owned(int h, uint64_t owner);
const char* tls_error_for(uint64_t owner);
/* Ends everything a process holds. graceful = 0 sends nothing and never
 * waits; the network stack then frees the TCP connections underneath. */
void tls_release_owner(uint64_t owner, int graceful);

#endif
