/* Sends every UDP datagram back to its sender:  udpecho.elf [port]  (default 7)
 * Run it in the background ("udpecho.elf &") and stop it with "kill <pid>". */
#include "ao.h"

AO_NEEDS(AO_NET);

void _start(void) {
    int port = 0;
    const char* text = ao_argc() > 1 ? ao_argv(1) : "7";
    while (*text >= '0' && *text <= '9' && port < 65536) port = port * 10 + (*text++ - '0');

    int sock = (port > 0 && port < 65536) ? ao_udp_open((uint16_t)port) : AO_NET_ERR;
    if (sock < 0) {
        ao_println("udpecho: cannot open the port");
        ao_exit(1);
    }
    ao_print("udpecho: port ");
    ao_printint(port);
    ao_putchar('\n');

    static char buf[1472];
    for (;;) {
        ao_addr_t ip;
        uint16_t from;
        int n = ao_recv_from(sock, buf, sizeof(buf), &ip, &from);
        if (n > 0) ao_send_to(sock, &ip, from, buf, (uint16_t)n);
        else if (n != AO_NET_TIMEOUT) ao_exit(1);
    }
}
