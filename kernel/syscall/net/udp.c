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
    uint32_t size = len;
    void* piece = len <= NET_UDP_MAX ? user_piece(&size) : 0;
    if (!piece || copy_from_user(piece, data, len) != 0) return SOCK_ERR;
    int r = net_udp_sendto(sock - SOCK_UDP, to, port, piece, len);
    return r == 0 ? (int)len : SOCK_ERR;
}

int sys_sendto(int sock, uint64_t msg_addr) {
    udp_msg_t msg;
    if (copy_from_user(&msg, msg_addr, sizeof msg) != 0) return SOCK_ERR;
    return send_datagram(sock, net_v4(msg.ip), msg.port, msg.data, msg.len);
}

int sys_sendtoaddr(int sock, uint64_t msg_addr) {
    udp_to_t msg;
    if (copy_from_user(&msg, msg_addr, sizeof msg) != 0) return SOCK_ERR;
    return send_datagram(sock, msg.addr, msg.port, msg.data, msg.len);
}

/* Waits as long as the socket's time says; fills in the sender. */
static int receive_datagram(int sock, uint64_t data, uint16_t len, net_addr_t* from, uint16_t* port) {
    uint64_t pid = sock_pid();
    if (!pid || !net_udp_owned(sock - SOCK_UDP, pid)) return SOCK_ERR;
    uint32_t size = len < NET_UDP_MAX ? len : NET_UDP_MAX;
    char* piece = len && user_out_ok(data, len) ? user_piece(&size) : 0;
    if (!piece) return SOCK_ERR;
    *piece = 0;                 /* an empty datagram counts as one byte */
    uint32_t start = timer_get_ticks(), limit = sock_times(sock)->recv, slice;
    int n;
    do {
        slice = sock_slice(start, limit);
        n = net_udp_recvfrom(sock - SOCK_UDP, piece, (uint16_t)size, from, port, slice);
    } while (n == 0 && slice);
    if (n > 0 && copy_to_user(data, piece, (uint32_t)n) != 0) return SOCK_ERR;
    return n > 0 ? n : n == 0 ? SOCK_TIMEOUT : SOCK_ERR;
}

int sys_recvfrom(int sock, uint64_t msg_addr) {
    udp_msg_t msg;
    if (!user_out_ok(msg_addr, sizeof msg) || copy_from_user(&msg, msg_addr, sizeof msg) != 0) return SOCK_ERR;
    net_addr_t from;
    int n = receive_datagram(sock, msg.data, msg.len, &from, &msg.port);
    if (n <= 0) return n;
    msg.ip = net_to_v4(from);
    return copy_to_user(msg_addr, &msg, sizeof msg) == 0 ? n : SOCK_ERR;
}

int sys_recvfromaddr(int sock, uint64_t msg_addr) {
    udp_to_t msg;
    if (!user_out_ok(msg_addr, sizeof msg) || copy_from_user(&msg, msg_addr, sizeof msg) != 0) return SOCK_ERR;
    int n = receive_datagram(sock, msg.data, msg.len, &msg.addr, &msg.port);
    return n <= 0 ? n : copy_to_user(msg_addr, &msg, sizeof msg) == 0 ? n : SOCK_ERR;
}
