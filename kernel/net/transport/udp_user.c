/* The UDP sockets handed out to processes, over the ones in udp.c. */
#include "net_internal.h"

#define DHCP_CLIENT_PORT 68

static uint16_t ports[64];          /* the local port of each socket number */

int net_udp_open(uint16_t port, uint64_t owner) {
    if (net_status.driver == NET_DRIVER_NONE) return NET_TCP_ERR_NO_NIC;
    if (port == DHCP_CLIENT_PORT) return NET_TCP_ERR_IN_USE;     /* the lease needs it */

    int sock = -1;
    if (port) {
        sock = udp_bind(port);
    } else {
        for (int attempt = 0; attempt < 8 && sock < 0; attempt++) {
            port = (uint16_t)(52000 + net_rand32() % 12000);
            sock = udp_bind(port);
        }
    }
    if (sock < 0) return NET_TCP_ERR_IN_USE;        /* taken, or no free socket */
    ports[sock] = port;
    udp_set_owner(sock, owner);
    return sock;
}

int net_udp_owned(int sock, uint64_t owner) { return udp_owned(sock, owner); }

int net_udp_ready(int sock) { return NET_READY_OUT | (udp_waiting(sock) ? NET_READY_IN : 0); }

void net_udp_close(int sock) { udp_unbind(sock); }

int net_udp_sendto(int sock, net_addr_t ip, uint16_t port, const void* data, uint16_t len) {
    if (sock < 0 || sock >= 64 || net_addr_eq(ip, net_v4(0)) || net_addr_none(ip) || !port || len > (net_is_v4(ip) ? UDP_DGRAM_MAX : UDP6_SEND_MAX)) return -1;
    return udp_send_from(ports[sock], ip, port, data, len) == 0 ? 0 : -1;
}

int net_udp_recvfrom(int sock, void* buf, uint16_t max, net_addr_t* ip, uint16_t* port,
                     uint32_t timeout_ticks) {
    return udp_recv(sock, buf, max, ip, port, timeout_ticks);
}
