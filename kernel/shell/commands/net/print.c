/* Address printing shared by the network commands. */
#include "../commands_internal.h"

void put_u32(uint32_t n) {
    char tmp[12];
    int i = 0;
    if (n == 0) tmp[i++] = '0';
    while (n) { tmp[i++] = (char)('0' + n % 10); n /= 10; }
    while (i) terminal_putchar(tmp[--i]);
}

void put_ip(uint32_t ip) {
    for (int i = 3; i >= 0; i--) {
        put_u32((ip >> (i * 8)) & 0xFF);
        if (i) terminal_putchar('.');
    }
}

void put_mac(const uint8_t* m) {
    const char* h = "0123456789abcdef";
    for (int i = 0; i < 6; i++) {
        if (i) terminal_putchar(':');
        terminal_putchar(h[m[i] >> 4]);
        terminal_putchar(h[m[i] & 15]);
    }
}

void print_hex16(uint16_t v) {
    const char* h = "0123456789ABCDEF";
    terminal_writestring("0x");
    for (int i = 12; i >= 0; i -= 4) terminal_putchar(h[(v >> i) & 0xF]);
}

void print_ip_addr(uint32_t ip) {
    for (int i = 3; i >= 0; i--) {
        print_uint32((ip >> (i * 8)) & 0xFF);
        if (i) terminal_putchar('.');
    }
}
