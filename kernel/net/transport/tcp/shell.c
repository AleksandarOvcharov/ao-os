/* One connection at a time for the tcp-* shell commands, and its status text. */
#include "tcp_internal.h"

static int current = -1;

int net_tcp_connect(uint32_t ip, uint16_t port) {
    if (current >= 0) net_tcp_release(current);
    int h = net_tcp_open(ip, port);
    if (h >= 0) { current = h; return 1; }
    if (h == NET_TCP_ERR_NO_NIC) return -1;
    return 0;
}

int net_tcp_send(const char* data, uint16_t len) {
    if (!data || len == 0 || current < 0) return -1;
    return net_tcp_write(current, data, len);
}

int net_tcp_recv(char* buf, uint32_t max) {
    if (!buf || max == 0) return -1;
    int n = current >= 0 ? net_tcp_read(current, buf, max - 1, 0) : 0;
    if (n < 0) n = 0;
    buf[n] = '\0';
    return n;
}

void net_tcp_close(void) {
    if (current >= 0) net_tcp_release(current);
    current = -1;
}

static const char* state_name(tcp_state_t s) {
    switch (s) {
    case TCP_CLOSED: return "CLOSED";
    case TCP_SYN_SENT: return "SYN_SENT";
    case TCP_ESTABLISHED: return "ESTABLISHED";
    case TCP_FIN_WAIT_1: return "FIN_WAIT_1";
    case TCP_FIN_WAIT_2: return "FIN_WAIT_2";
    case TCP_CLOSE_WAIT: return "CLOSE_WAIT";
    case TCP_CLOSING: return "CLOSING";
    case TCP_LAST_ACK: return "LAST_ACK";
    default: return "UNKNOWN";
    }
}

int net_format_tcp_status(char* buffer, uint32_t* size, uint32_t max_size) {
    if (!buffer || !size || max_size == 0) return -1;
    uint32_t pos = 0;
    tcp_conn_t* c = tcp_get(current);
    net_append_str(buffer, &pos, max_size, "state=");
    net_append_str(buffer, &pos, max_size, c ? state_name(c->state) : "CLOSED");
    if (c) {
        net_append_str(buffer, &pos, max_size, " local_port=");
        net_append_u32(buffer, &pos, max_size, c->local_port);
        net_append_str(buffer, &pos, max_size, " remote=");
        net_append_ip(buffer, &pos, max_size, c->remote_ip);
        net_append_str(buffer, &pos, max_size, ":");
        net_append_u32(buffer, &pos, max_size, c->remote_port);
        net_append_str(buffer, &pos, max_size, " buffered=");
        net_append_u32(buffer, &pos, max_size, c->rx_count);
        if (c->fin_received) net_append_str(buffer, &pos, max_size, " peer-closed");
    }
    net_append_str(buffer, &pos, max_size, "\n");
    buffer[pos < max_size ? pos : max_size - 1] = '\0';
    *size = pos;
    return 0;
}
