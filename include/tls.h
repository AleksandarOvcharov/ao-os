#ifndef TLS_H
#define TLS_H

/* TLS 1.3 and 1.2 client with certificate verification (kernel/net/tls/).
 * One connection at a time. */

#include <stdint.h>

/* Connects to ip:port and performs the handshake, checking that the server's
 * certificate chains to a built-in root and is valid for host right now.
 * 0 on success, -1 on failure - tls_error() says why. */
int tls_open(const char* host, uint32_t ip, uint16_t port);
/* 0 when everything was sent, -1 on error. */
int tls_write(const void* data, uint32_t len);
/* >0 bytes read, 0 = nothing within timeout_ticks, -1 = the server closed the
 * connection properly, -2 = error or the connection was cut off. */
int tls_read(void* buf, uint32_t max, uint32_t timeout_ticks);
void tls_close(void);
/* Why the last call failed. */
const char* tls_error(void);

#endif
