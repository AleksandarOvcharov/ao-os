/* UDP for user programs. */
#include "sockets.h"
#include "timer.h"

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
    uint64_t pid = sock_pid();
    if (!pid || port > 0xFFFF) return SOCK_ERR;
    int s = net_udp_open((uint16_t)port, pid);
    return s < 0 ? s : sock_opened(s + SOCK_UDP);
}

static int send_datagram(int sock, net_addr_t to, uint16_t port, uint64_t data, uint16_t len) {
    uint64_t pid = sock_pid();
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

/* Waits as long as the socket's time says; fills in the sender. */
static int receive_datagram(int sock, uint64_t data, uint16_t len, net_addr_t* from, uint16_t* port) {
    uint64_t pid = sock_pid();
    if (!pid || !net_udp_owned(sock - SOCK_UDP, pid)) return SOCK_ERR;
    if (!len || !user_out_ok(data, len)) return SOCK_ERR;
    uint32_t start = timer_get_ticks(), limit = sock_times(sock)->recv, slice;
    int n;
    do {
        slice = sock_slice(start, limit);
        n = net_udp_recvfrom(sock - SOCK_UDP, (void*)(uintptr_t)data, len, from, port, slice);
    } while (n == 0 && slice);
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
