/* TCP for user programs, and what a TLS connection does like one. */
#include "sockets.h"
#include "timer.h"

int sys_resolve(uint64_t name_addr, uint64_t ip_addr) {
    char name[128];
    if (user_str_copy(name, name_addr, sizeof name) <= 0 || !user_out_ok(ip_addr, sizeof(uint32_t))) return SOCK_ERR;
    net_host_t host;
    if (net_dns_resolve_for(name, &host, sock_pid()) != 1) return SOCK_ERR;
    for (int i = 0; i < host.n; i++) {
        uint32_t ip = net_to_v4(host.a[i]);
        if (ip) return copy_to_user(ip_addr, &ip, sizeof ip) == 0 ? 0 : SOCK_ERR;
    }
    return SOCK_ERR;
}

/* Up to two addresses of either kind, the better one first; returns how many. */
int sys_lookup(uint64_t name_addr, uint64_t out_addr) {
    char name[128];
    net_host_t host;
    if (user_str_copy(name, name_addr, sizeof name) <= 0 || !user_out_ok(out_addr, sizeof host.a)) return SOCK_ERR;
    if (net_dns_resolve_for(name, &host, sock_pid()) != 1) return SOCK_ERR;
    return copy_to_user(out_addr, host.a, (size_t)host.n * sizeof host.a[0]) == 0 ? host.n : SOCK_ERR;
}

int sys_connect(uint32_t ip, uint32_t port) {
    uint64_t pid = sock_pid();
    if (!pid || !ip || !port || port > 0xFFFF) return SOCK_ERR;
    net_host_t to = { .a = { net_v4(ip) }, .n = 1 };
    return sock_opened(net_tcp_open_for(&to, (uint16_t)port, pid));
}

/* Does not wait: SYS_POLL says when it is connected. */
int sys_connectstart(uint64_t ip_addr, uint32_t port) {
    uint64_t pid = sock_pid();
    net_addr_t ip;
    if (!pid || !port || port > 0xFFFF || copy_from_user(&ip, ip_addr, sizeof ip) != 0) return SOCK_ERR;
    return sock_opened(net_tcp_start(ip, (uint16_t)port, pid));
}

int sys_connecthost(uint64_t host_addr, uint32_t port) {
    uint64_t pid = sock_pid();
    char name[128];
    net_host_t to;
    if (!pid || !port || port > 0xFFFF || user_str_copy(name, host_addr, sizeof name) <= 0) return SOCK_ERR;
    if (net_dns_resolve_for(name, &to, pid) != 1) return SOCK_ERR;
    return sock_opened(net_tcp_open_for(&to, (uint16_t)port, pid));
}

int sys_listen(uint32_t port) {
    uint64_t pid = sock_pid();
    if (!pid || !port || port > 0xFFFF) return SOCK_ERR;
    int l = net_tcp_listen((uint16_t)port, pid);
    return l < 0 ? l : sock_opened(l + SOCK_LISTENER);
}

int sys_accept(int sock, uint32_t timeout_ticks) {
    uint64_t pid = sock_pid();
    if (!pid || !net_tcp_listener_owned(sock - SOCK_LISTENER, pid)) return SOCK_ERR;
    uint32_t start = timer_get_ticks(), limit = timeout_ticks ? timeout_ticks : sock_times(sock)->recv, slice;
    int h = NET_TCP_ERR_TIMEOUT;
    do {
        slice = sock_slice(start, limit);
        if (!slice) net_poll();
        if (slice || net_tcp_listener_ready(sock - SOCK_LISTENER)) h = net_tcp_accept(sock - SOCK_LISTENER, slice ? slice : 1);
    } while (h == NET_TCP_ERR_TIMEOUT && slice);
    if (h == NET_TCP_ERR_TIMEOUT) return SOCK_TIMEOUT;
    return h < 0 ? SOCK_ERR : sock_opened(h);
}

/* The bytes that the connection took before the time was over; it sends them by itself. */
static int send_some(int sock, const uint8_t* data, uint32_t len, uint32_t start, uint32_t limit) {
    uint32_t done = 0, slice;
    do {
        slice = sock_slice(start, limit);
        net_poll();
        int n = net_tcp_queue(sock, data + done, len - done);
        if (n < 0) return done ? (int)done : SOCK_ERR;
        done += (uint32_t)n;
        asm volatile("pause");
    } while (done < len && slice);
    return done ? (int)done : SOCK_TIMEOUT;
}

int sys_send(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = sock_pid();
    int tls = sock_is_tls(sock);
    if (!pid || !(tls ? tls_owned(sock - SOCK_TLS, pid) : net_tcp_owned(sock, pid))) return SOCK_ERR;
    if (len == 0) return 0;
    if (len > 0x100000 || !user_buf_ok(addr, len)) return SOCK_ERR;
    uint32_t start = timer_get_ticks(), limit = sock_times(sock)->send, size = len, done = 0, want;
    void* piece = user_piece(&size);
    if (!piece) return SOCK_ERR;
    int n;
    do {
        want = len - done < size ? len - done : size;
        if (copy_from_user(piece, addr + done, want) != 0) n = SOCK_ERR;
        /* shortcut: TLS always waits until all of it has arrived; queue whole records when a program needs more. */
        else if (tls) n = tls_write(sock - SOCK_TLS, piece, want) == 0 ? (int)want : SOCK_ERR;
        else n = limit == AO_FOREVER ? net_tcp_write(sock, piece, want) : send_some(sock, piece, want, start, limit);
        if (n > 0) done += (uint32_t)n;
    } while (n == (int)want && done < len);
    if (tls && n < 0) return SOCK_ERR;          /* a broken connection: what arrived does not count */
    return done ? (int)done : n;
}

/* >0 bytes, 0 = the peer closed, SOCK_TIMEOUT = nothing yet. */
int sys_recv(int sock, uint64_t addr, uint32_t len) {
    uint64_t pid = sock_pid();
    int tls = sock_is_tls(sock);
    if (!pid || !(tls ? tls_owned(sock - SOCK_TLS, pid) : net_tcp_owned(sock, pid))) return SOCK_ERR;
    if (len == 0 || len > 0x100000 || !user_out_ok(addr, len)) return SOCK_ERR;
    void* piece = user_piece(&len);
    if (!piece) return SOCK_ERR;
    uint32_t start = timer_get_ticks(), limit = sock_times(sock)->recv, slice;
    int n;
    do {
        slice = sock_slice(start, limit);
        n = tls ? tls_read(sock - SOCK_TLS, piece, len, slice) : net_tcp_read(sock, piece, len, slice);
    } while (n == 0 && slice);
    if (n > 0) return copy_to_user(addr, piece, (uint32_t)n) == 0 ? n : SOCK_ERR;
    if (n == 0) return SOCK_TIMEOUT;
    return tls && n == -2 ? SOCK_ERR : 0;       /* TLS: -1 = closed properly, -2 = cut off or broken */
}
