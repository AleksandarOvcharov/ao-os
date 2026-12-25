/* Sends datagrams to "udpecho" and checks what comes back:  udpping.aob <host> <port> */
#include "ao.h"

AO_NEEDS(AO_NET);

void _start(void) {
    static char out[1472], in[1472];
    ao_addr_t to[2], from;
    uint16_t port = 0, got;
    int failures = 0, sock = ao_udp_open(0);
    for (const char* p = ao_argv(2); *p; p++) port = (uint16_t)(port * 10 + *p - '0');
    if (sock < 0 || ao_lookup(ao_argv(1), to) < 1) { ao_println("failures: no address"); ao_exit(1); }

    for (int i = 0; i < (int)sizeof out; i++) out[i] = (char)(i * 7);
    for (int len = 1; len <= 1232; len += 1231) {
        int n = ao_send_to(sock, &to[0], port, out, (uint16_t)len) == len ? ao_recv_from(sock, in, sizeof in, &from, &got) : -9;
        int same = n == len && got == port;
        for (int i = 0; i < 16; i++) same &= from.b[i] == to[0].b[i];
        for (int i = 0; i < len; i++) same &= in[i] == out[i];
        failures += !same;
    }
    failures += to[0].b[0] && ao_send_to(sock, &to[0], port, out, 1300) != AO_NET_ERR;     /* too long for IPv6 */
    failures += syscall(SYS_LOOKUP, (uintptr_t)"::1", 0x100000, 0) != -1;                 /* the kernel's memory */
    failures += syscall(SYS_RECVFROMADDR, (uint64_t)sock, 0x100000, 0) != -1;
    failures += syscall(SYS_SENDTOADDR, (uint64_t)sock, 0x100000, 0) != -1;
    failures += ao_connect_host("not a name..", 80) >= 0;
    ao_print("failures: ");
    ao_printint(failures);
    ao_println(" of udpping");
    ao_exit(failures);
}
