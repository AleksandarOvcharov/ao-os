/* Raw UDP and TCP commands. */
#include "../commands_internal.h"

void cmd_udp_send(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: udp-send <ip> <port> <text>\n");
        return;
    }
    char ipbuf[64];
    int i = 0, j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(ipbuf) - 1) ipbuf[j++] = args[i++];
    ipbuf[j] = '\0';
    while (args[i] == ' ') i++;
    uint32_t port = 0;
    while (args[i] >= '0' && args[i] <= '9') port = port * 10 + (uint32_t)(args[i++] - '0');
    while (args[i] == ' ') i++;
    if (!ipbuf[0] || port == 0 || port > 65535 || !args[i]) {
        terminal_writestring("Usage: udp-send <ip> <port> <text>\n");
        return;
    }
    net_addr_t ip;
    if (!net_parse_addr(ipbuf, &ip)) {
        terminal_writestring("Invalid address\n");
        return;
    }
    uint16_t len = (uint16_t)strlen(&args[i]);
    int r = net_send_udp(ip, (uint16_t)port, &args[i], len);
    if (r > 0 || r == 0) terminal_writestring("udp packet queued or ARP requested\n");
    else terminal_writestring("udp-send failed\n");
}

void cmd_udp_listen(void) {
    net_poll();
    char buffer[512];
    uint32_t size = 0;
    if (net_format_udp(buffer, &size, sizeof(buffer)) == 0) terminal_writestring(buffer);
    else terminal_writestring("udp-listen failed\n");
}

void cmd_tcp_connect(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: tcp-connect <host|ip> <port>\n");
        return;
    }
    char ipbuf[64];
    int i = 0, j = 0;
    while (args[i] && args[i] != ' ' && j < (int)sizeof(ipbuf) - 1) ipbuf[j++] = args[i++];
    ipbuf[j] = '\0';
    while (args[i] == ' ') i++;
    uint32_t port = 0;
    while (args[i] >= '0' && args[i] <= '9') port = port * 10 + (uint32_t)(args[i++] - '0');
    if (!ipbuf[0] || port == 0 || port > 65535) {
        terminal_writestring("Usage: tcp-connect <host|ip> <port>\n");
        return;
    }
    net_host_t host;
    if (net_dns_resolve(ipbuf, &host) != 1) {
        terminal_writestring("Could not resolve host\n");
        return;
    }
    int r = net_tcp_connect(&host, (uint16_t)port);
    if (r > 0) terminal_writestring("connected\n");
    else if (r == 0) terminal_writestring("tcp-connect timed out or next hop unresolved\n");
    else terminal_writestring("tcp-connect failed: no supported NIC or TX error\n");
}

void cmd_tcp_send(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: tcp-send <text>\n");
        return;
    }
    int r = net_tcp_send(args, (uint16_t)strlen(args));
    if (r >= 0) terminal_writestring("sent\n");
    else terminal_writestring("tcp-send failed: not connected, or text too long (max 256)\n");
}

void cmd_tcp_recv(void) {
    char buffer[512];
    int n = net_tcp_recv(buffer, sizeof(buffer));
    if (n < 0) {
        terminal_writestring("tcp-recv failed\n");
        return;
    }
    if (n == 0) {
        terminal_writestring("(nothing received)\n");
        return;
    }
    terminal_writestring(buffer);
    terminal_writestring("\n");
}

void cmd_tcp_close(void) {
    net_tcp_close();
    terminal_writestring("closed\n");
}

void cmd_tcp_status(void) {
    char buffer[128];
    uint32_t size = 0;
    if (net_format_tcp_status(buffer, &size, sizeof(buffer)) == 0) terminal_writestring(buffer);
    else terminal_writestring("tcp-status failed\n");
}
