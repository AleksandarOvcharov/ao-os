/* Socket system calls of user programs: TCP, UDP and TLS.
 *
 * A socket number is a TCP connection handle, a listener handle plus
 * SOCK_LISTENER, a UDP socket plus SOCK_UDP, or a TLS handle plus SOCK_TLS.
 * The network stack remembers who owns each. */
#include "syscall_internal.h"
#include "net.h"
#include "tls.h"
#include "entropy.h"
#include "ksignal.h"
#include "thread.h"
#include "string.h"

#define SOCK_LISTENER  0x100
#define SOCK_UDP       0x200
#define SOCK_TLS       0x300

static int is_tls(int sock) { return sock >= SOCK_TLS && sock < SOCK_TLS + TLS_MAX_CONNS; }
#define RECV_TICKS     1000     /* 10 s without data: SYS_RECV returns -2 */

#define SOCK_ERR       (-1)
#define SOCK_TIMEOUT   (-2)

static uint64_t self_pid(void) {
    process_t* p = process_get_current();
    return (p && p->is_user) ? p->pid : 0;
}

/* Before a call that may wait for a socket: 0, or -1 if another thread is in one that does not go with it.
 * None may close a socket under another; two may use one at once, but not with TLS, whose records have an order. */
int net_socket_use(int sock, int alone) {
    process_t *me = thread_current(), *list;
    int n = process_list(&list), taken = 0;
    uint64_t flags = arch_irq_save();
    for (int i = 0; i < n; i++)
        taken |= (alone || is_tls(sock)) && &list[i] != me && list[i].program == me->program && list[i].state != PROC_TERMINATED && list[i].socket == sock + 1;
    if (!taken) me->socket = sock + 1;
    arch_irq_restore(flags);
    return taken ? -1 : 0;
}

int sys_resolve(uint64_t name_addr, uint64_t ip_addr) {
    char name[128];
    if (user_str_copy(name, name_addr, sizeof name) <= 0 || !user_out_ok(ip_addr, sizeof(uint32_t))) return SOCK_ERR;
    net_host_t host;
    if (net_dns_resolve_for(name, &host, self_pid()) != 1) return SOCK_ERR;
    for (int i = 0; i < host.n; i++) {
        uint32_t ip = net_to_v4(host.a[i]);
        if (ip) { *(uint32_t*)(uintptr_t)ip_addr = ip; return 0; }
    }
    return SOCK_ERR;
}

/* Up to two addresses of either kind, the better one first; returns how many. */
int sys_lookup(uint64_t name_addr, uint64_t out_addr) {
    char name[128];
    net_host_t host;
    if (user_str_copy(name, name_addr, sizeof name) <= 0 || !user_out_ok(out_addr, sizeof host.a)) return SOCK_ERR;
    if (net_dns_resolve_for(name, &host, self_pid()) != 1) return SOCK_ERR;
    memcpy((void*)(uintptr_t)out_addr, host.a, (size_t)host.n * sizeof host.a[0]);
    return host.n;
}

int sys_connect(uint32_t ip, uint32_t port) {
    uint64_t pid = self_pid();
    if (!pid || !ip || !port || port > 0xFFFF) return SOCK_ERR;
    net_host_t to = { .a = { net_v4(ip) }, .n = 1 };
    return net_tcp_open_for(&to, (uint16_t)port, pid);
}

int sys_connecthost(uint64_t host_addr, uint32_t port) {
    uint64_t pid = self_pid();
    char name[128];
    net_host_t to;
    if (!pid || !port || port > 0xFFFF || user_str_copy(name, host_addr, sizeof name) <= 0) return SOCK_ERR;
    if (net_dns_resolve_for(name, &to, pid) != 1) return SOCK_ERR;
    return net_tcp_open_for(&to, (uint16_t)port, pid);
}

int sys_listen(uint32_t port) {
    uint64_t pid = self_pid();
    if (!pid || !port || port > 0xFFFF) return SOCK_ERR;
    int l = net_tcp_listen((uint16_t)port, pid);
    return l < 0 ? l : l + SOCK_LISTENER;
}

int sys_accept(int sock, uint32_t timeout_ticks) {
    uint64_t pid = self_pid();
    if (!pid || !net_tcp_listener_owned(sock - SOCK_LISTENER, pid)) return SOCK_ERR;
    /* In short waits, so that a signal can end an endless one. */
    int h;
    uint32_t waited = 0;
    do {
        uint32_t slice = timeout_ticks && timeout_ticks - waited < 10 ? timeout_ticks - waited : 10;
        h = net_tcp_accept(sock - SOCK_LISTENER, slice);
        waited += slice;
    } while (h == NET_TCP_ERR_TIMEOUT && !signal_interrupted() && (!timeout_ticks || waited < timeout_ticks));
    if (h == NET_TCP_ERR_TIMEOUT) return SOCK_TIMEOUT;
    return h < 0 ? SOCK_ERR : h;
}

int sys_send(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = self_pid();
    int tls = is_tls(sock);
    if (!pid || !(tls ? tls_owned(sock - SOCK_TLS, pid) : net_tcp_owned(sock, pid))) return SOCK_ERR;
    if (len == 0) return 0;
    if (len > 0x100000 || !user_buf_ok(addr, len)) return SOCK_ERR;
    const void* data = (const void*)(uintptr_t)addr;
    if (tls) return tls_write(sock - SOCK_TLS, data, len) == 0 ? (int)len : SOCK_ERR;
    return net_tcp_write(sock, data, len);
}

/* >0 bytes, 0 = the peer closed, SOCK_TIMEOUT = nothing yet. */
int sys_recv(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = self_pid();
    int tls = is_tls(sock);
    if (!pid || !(tls ? tls_owned(sock - SOCK_TLS, pid) : net_tcp_owned(sock, pid))) return SOCK_ERR;
    if (len == 0 || len > 0x100000 || !user_out_ok(addr, len)) return SOCK_ERR;
    if (tls) {                  /* -1 = closed properly, -2 = cut off or broken */
        int got = tls_read(sock - SOCK_TLS, (void*)(uintptr_t)addr, len, RECV_TICKS);
        if (got > 0) return got;
        return got == 0 ? SOCK_TIMEOUT : (got == -1 ? 0 : SOCK_ERR);
    }
    int n = net_tcp_read(sock, (void*)(uintptr_t)addr, len, RECV_TICKS);
    if (n > 0) return n;
    return n == 0 ? SOCK_TIMEOUT : 0;
}

int sys_sockclose(int sock) {
    uint64_t pid = self_pid();
    if (!pid) return SOCK_ERR;
    if (net_tcp_listener_owned(sock - SOCK_LISTENER, pid)) net_tcp_unlisten(sock - SOCK_LISTENER);
    else if (net_tcp_owned(sock, pid)) net_tcp_release(sock);
    else if (net_udp_owned(sock - SOCK_UDP, pid)) net_udp_close(sock - SOCK_UDP);
    else if (is_tls(sock) && tls_owned(sock - SOCK_TLS, pid)) tls_close(sock - SOCK_TLS);
    else return SOCK_ERR;
    return 0;
}

void sys_net_exit(void) {
    if (process_get_current()->threads == 1) net_release_owner(self_pid(), 1);
}

/* ── UDP ────────────────────────────────────────────────────────────────── */

/* Must match ao_udp_msg_t in ao.h. */
typedef struct {
    uint32_t ip;
    uint16_t port;
    uint16_t len;           /* to send, or the room in data */
    uint64_t data;
} udp_msg_t;

/* Must match ao_udp_to_t in ao.h. */
typedef struct {
    net_addr_t addr;
    uint16_t port;
    uint16_t len;
    uint32_t unused;
    uint64_t data;
} udp_to_t;

int sys_udpopen(uint32_t port) {
    uint64_t pid = self_pid();
    if (!pid || port > 0xFFFF) return SOCK_ERR;
    int s = net_udp_open((uint16_t)port, pid);
    return s < 0 ? s : s + SOCK_UDP;
}

static int send_datagram(int sock, net_addr_t to, uint16_t port, uint64_t data, uint16_t len) {
    uint64_t pid = self_pid();
    if (!pid || !net_udp_owned(sock - SOCK_UDP, pid)) return SOCK_ERR;
    if (len > NET_UDP_MAX || (len && !user_buf_ok(data, len))) return SOCK_ERR;
    int r = net_udp_sendto(sock - SOCK_UDP, to, port, (const void*)(uintptr_t)data, len);
    return r == 0 ? (int)len : SOCK_ERR;
}

int sys_sendto(int sock, uint64_t msg_addr) {
    if (!user_buf_ok(msg_addr, sizeof(udp_msg_t))) return SOCK_ERR;
    udp_msg_t msg = *(const udp_msg_t*)(uintptr_t)msg_addr;
    return send_datagram(sock, net_v4(msg.ip), msg.port, msg.data, msg.len);
}

int sys_sendtoaddr(int sock, uint64_t msg_addr) {
    if (!user_buf_ok(msg_addr, sizeof(udp_to_t))) return SOCK_ERR;
    udp_to_t msg = *(const udp_to_t*)(uintptr_t)msg_addr;
    return send_datagram(sock, msg.addr, msg.port, msg.data, msg.len);
}

/* Waits up to 10 s; fills in the sender. */
static int receive_datagram(int sock, uint64_t data, uint16_t len, net_addr_t* from, uint16_t* port) {
    uint64_t pid = self_pid();
    if (!pid || !net_udp_owned(sock - SOCK_UDP, pid)) return SOCK_ERR;
    if (!len || !user_out_ok(data, len)) return SOCK_ERR;
    int n = net_udp_recvfrom(sock - SOCK_UDP, (void*)(uintptr_t)data, len, from, port, RECV_TICKS);
    return n > 0 ? n : n == 0 ? SOCK_TIMEOUT : SOCK_ERR;
}

int sys_recvfrom(int sock, uint64_t msg_addr) {
    if (!user_out_ok(msg_addr, sizeof(udp_msg_t))) return SOCK_ERR;
    udp_msg_t* msg = (udp_msg_t*)(uintptr_t)msg_addr;
    net_addr_t from;
    uint16_t port;
    int n = receive_datagram(sock, msg->data, msg->len, &from, &port);
    if (n <= 0) return n;
    msg->ip = net_to_v4(from);
    msg->port = port;
    return n;
}

int sys_recvfromaddr(int sock, uint64_t msg_addr) {
    if (!user_out_ok(msg_addr, sizeof(udp_to_t))) return SOCK_ERR;
    udp_to_t* msg = (udp_to_t*)(uintptr_t)msg_addr;
    net_addr_t from;
    uint16_t port;
    int n = receive_datagram(sock, msg->data, msg->len, &from, &port);
    if (n <= 0) return n;
    msg->addr = from;
    msg->port = port;
    return n;
}

/* ── TLS ────────────────────────────────────────────────────────────────── */

int sys_tlsconnect(uint64_t host_addr, uint32_t port) {
    uint64_t pid = self_pid();
    char host[128];
    if (!pid || !port || port > 0xFFFF || user_str_copy(host, host_addr, sizeof host) <= 0) return SOCK_ERR;
    net_host_t to;
    if (net_dns_resolve_for(host, &to, pid) != 1) return SOCK_ERR;
    int h = tls_open_for(host, &to, (uint16_t)port, pid);
    return h < 0 ? SOCK_ERR : SOCK_TLS + h;
}

/* Why the last TLS call failed. */
int sys_tlserror(uint64_t addr, uint32_t len) {
    if (!len || len > 0x1000 || !user_out_ok(addr, len)) return SOCK_ERR;
    char* out = (char*)(uintptr_t)addr;
    const char* why = tls_error_for(self_pid());
    uint32_t i = 0;
    for (; why[i] && i + 1 < len; i++) out[i] = why[i];
    out[i] = '\0';
    return (int)i;
}
