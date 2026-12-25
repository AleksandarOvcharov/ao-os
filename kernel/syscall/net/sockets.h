#ifndef SYSCALL_SOCKETS_H
#define SYSCALL_SOCKETS_H

/* Private to kernel/syscall/net/.
 *
 *   socket.c  what all kinds share: waiting, options, closing
 *   tcp.c     names, connecting, listening, sending and receiving (TLS too)
 *   udp.c     datagrams
 *   tls.c     opening a TLS connection
 *   poll.c    waiting for several sockets
 *
 * A socket number is a TCP connection handle, a listener handle plus
 * SOCK_LISTENER, a UDP socket plus SOCK_UDP, or a TLS handle plus SOCK_TLS.
 * The network stack remembers who owns each. */

#include "../syscall_internal.h"
#include "net.h"
#include "tls.h"

#define SOCK_LISTENER  0x100
#define SOCK_UDP       0x200
#define SOCK_TLS       0x300

#define RECV_TICKS     1000     /* 10 s without data, unless the program wants something else */

#define SOCK_ERR       (-1)
#define SOCK_TIMEOUT   (-2)

typedef struct {
    uint32_t recv, send;        /* ticks, or AO_FOREVER; 0 = never wait */
} sock_times_t;

uint64_t sock_pid(void);        /* 0 = not a program */
static inline int sock_is_tls(int sock) { return sock >= SOCK_TLS && sock < SOCK_TLS + TLS_MAX_CONNS; }
int  sock_owned(int sock, uint64_t pid);
sock_times_t* sock_times(int sock);
/* Every new socket goes through here: the usual times, whatever the number had before. */
int  sock_opened(int sock);
/* How long to wait now, in short pieces so that a signal can end it; 0 = the time is over. */
uint32_t sock_slice(uint32_t start, uint32_t limit);

#endif
