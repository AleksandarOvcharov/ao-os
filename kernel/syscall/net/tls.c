/* TLS for user programs. */
#include "sockets.h"

int sys_tlsconnect(uint64_t host_addr, uint32_t port) {
    uint64_t pid = sock_pid();
    char host[128];
    if (!pid || !port || port > 0xFFFF || user_str_copy(host, host_addr, sizeof host) <= 0) return SOCK_ERR;
    net_host_t to;
    if (net_dns_resolve_for(host, &to, pid) != 1) return SOCK_ERR;
    int h = tls_open_for(host, &to, (uint16_t)port, pid);
    return h < 0 ? SOCK_ERR : sock_opened(SOCK_TLS + h);
}

/* Why the last TLS call failed. */
int sys_tlserror(uint64_t addr, uint32_t len) {
    if (!len || len > 0x1000 || !user_out_ok(addr, len)) return SOCK_ERR;
    const char* why = tls_error_for(sock_pid());
    uint32_t n = (uint32_t)strlen(why);
    if (n >= len) n = len - 1;
    return copy_to_user(addr, why, n) == 0 && copy_to_user(addr + n, "", 1) == 0 ? (int)n : SOCK_ERR;
}
