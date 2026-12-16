/* A plain HTTP client built on the socket calls:
 *     fetch.elf <host> [port] [path] */
#include "ao.h"

static void append(char* out, int* used, int max, const char* s) {
    while (*s && *used < max - 1) out[(*used)++] = *s++;
    out[*used] = '\0';
}

void _start(void) {
    if (ao_argc() < 2) {
        ao_println("usage: fetch.elf <host> [port] [path]");
        ao_exit(1);
    }
    const char* host = ao_argv(1);
    const char* port_text = ao_argc() > 2 ? ao_argv(2) : "80";
    const char* path = ao_argc() > 3 ? ao_argv(3) : "/";
    int port = 0;
    while (*port_text >= '0' && *port_text <= '9' && port < 65536) port = port * 10 + (*port_text++ - '0');

    uint32_t ip = 0;
    if (ao_resolve(host, &ip) != 0) {
        ao_println("fetch: cannot resolve the host");
        ao_exit(1);
    }
    int sock = ao_connect(ip, (uint16_t)port);
    if (sock < 0) {
        ao_println("fetch: cannot connect");
        ao_exit(1);
    }

    static char buf[1024];
    int used = 0;
    append(buf, &used, sizeof(buf), "GET ");
    append(buf, &used, sizeof(buf), path);
    append(buf, &used, sizeof(buf), " HTTP/1.1\r\nHost: ");
    append(buf, &used, sizeof(buf), host);
    append(buf, &used, sizeof(buf), "\r\nConnection: close\r\n\r\n");
    if (ao_send(sock, buf, (uint32_t)used) != used) {
        ao_println("fetch: send failed");
        ao_exit(1);
    }

    int total = 0, n;
    while ((n = ao_recv(sock, buf, sizeof(buf))) > 0) {
        ao_write(buf, (uint32_t)n);
        total += n;
    }
    ao_print("\nfetch: ");
    ao_printint(total);
    ao_println(n == 0 ? " bytes" : " bytes (stopped early)");
    ao_exit(n == 0 ? 0 : 1);
}
