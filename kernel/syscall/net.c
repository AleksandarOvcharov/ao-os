/* Socket system calls: TCP connections and listening ports of user programs.
 *
 * A socket number is a connection handle, or a listener handle plus
 * SOCK_LISTENER. The network stack remembers which process owns each one. */
#include "syscall_internal.h"
#include "net.h"

#define SOCK_LISTENER  0x100
#define RECV_TICKS     1000     /* 10 s without data: SYS_RECV returns -2 */

#define SOCK_ERR       (-1)
#define SOCK_TIMEOUT   (-2)

static uint64_t self_pid(void) {
    process_t* p = process_get_current();
    return (p && p->is_user) ? p->pid : 0;
}

int sys_resolve(uint64_t name_addr, uint64_t ip_addr) {
    long len = user_str_len(name_addr);
    if (len <= 0 || len > 127 || !user_out_ok(ip_addr, sizeof(uint32_t))) return SOCK_ERR;
    uint32_t ip = 0;
    if (net_dns_resolve_for((const char*)(uintptr_t)name_addr, &ip, self_pid()) != 1) return SOCK_ERR;
    *(uint32_t*)(uintptr_t)ip_addr = ip;
    return 0;
}

int sys_connect(uint32_t ip, uint32_t port) {
    uint64_t pid = self_pid();
    if (!pid || !ip || !port || port > 0xFFFF) return SOCK_ERR;
    return net_tcp_open_for(ip, (uint16_t)port, pid);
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
    int h = net_tcp_accept(sock - SOCK_LISTENER, timeout_ticks);
    if (h == NET_TCP_ERR_TIMEOUT) return SOCK_TIMEOUT;
    return h < 0 ? SOCK_ERR : h;
}

int sys_send(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = self_pid();
    if (!pid || !net_tcp_owned(sock, pid)) return SOCK_ERR;
    if (len == 0) return 0;
    if (len > 0x100000 || !user_buf_ok(addr, len)) return SOCK_ERR;
    return net_tcp_write(sock, (const void*)(uintptr_t)addr, len);
}

/* >0 bytes, 0 = the peer closed, SOCK_TIMEOUT = nothing yet. */
int sys_recv(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = self_pid();
    if (!pid || !net_tcp_owned(sock, pid)) return SOCK_ERR;
    if (len == 0 || len > 0x100000 || !user_out_ok(addr, len)) return SOCK_ERR;
    int n = net_tcp_read(sock, (void*)(uintptr_t)addr, len, RECV_TICKS);
    if (n > 0) return n;
    return n == 0 ? SOCK_TIMEOUT : 0;
}

int sys_sockclose(int sock) {
    uint64_t pid = self_pid();
    if (!pid) return SOCK_ERR;
    if (net_tcp_listener_owned(sock - SOCK_LISTENER, pid)) net_tcp_unlisten(sock - SOCK_LISTENER);
    else if (net_tcp_owned(sock, pid)) net_tcp_release(sock);
    else return SOCK_ERR;
    return 0;
}

void sys_net_exit(void) {
    net_release_owner(self_pid(), 1);
}
