/* netstat, ping and sconsole. */
#include "../commands_internal.h"

void cmd_netstat(void) {
    net_poll();
    const net_status_t* s = net_get_status();
    terminal_writestring("Network stack: ");
    terminal_writestring(s->initialized ? "initialized\n" : "not initialized\n");
    terminal_writestring("Driver:        ");
    terminal_writestring(net_driver_name(s->driver));
    terminal_writestring("\n");
    terminal_writestring("TX packets:    ");
    print_uint32(s->packets_tx);
    terminal_writestring("\nRX packets:    ");
    print_uint32(s->packets_rx);
    terminal_writestring("\nIRQs:          ");
    print_uint32(s->irq_count);
    terminal_writestring("\nRX errors:     ");
    print_uint32(s->rx_errors);
    terminal_writestring("\nDropped:       ");
    print_uint32(s->dropped);
    terminal_writestring("\nChecksum err:  ");
    print_uint32(s->checksum_errors);
    terminal_writestring("\nARP entries:   ");
    print_uint32(s->arp_entries);
    terminal_writestring("\n");
    if (s->driver != NET_DRIVER_NONE) {
        terminal_writestring("PCI:           bus ");
        terminal_putchar((char)('0' + (s->bus % 10)));
        terminal_writestring(", slot ");
        terminal_putchar((char)('0' + (s->slot % 10)));
        terminal_writestring(", function ");
        terminal_putchar((char)('0' + (s->function % 10)));
        terminal_writestring(", irq ");
        print_uint32(s->irq);
        terminal_writestring("\nVendor:        ");
        print_hex16(s->vendor_id);
        terminal_writestring("\nDevice:        ");
        print_hex16(s->device_id);
        terminal_writestring("\nI/O base:      ");
        print_hex16((uint16_t)s->io_base);
        terminal_writestring("\n");
    }
    terminal_writestring("Protocols:     IPv4 (ARP, DHCP, ICMP), IPv6 (NDP, SLAAC, ICMPv6, MLD), UDP, TCP\n");
}

void cmd_ping(const char* args) {
    if (!args || !*args) {
        terminal_writestring("Usage: ping <host|address>\n");
        return;
    }
    net_host_t host;
    if (net_dns_resolve(args, &host) != 1) {
        terminal_writestring("ping: could not resolve host\n");
        return;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t ms = 0;
        int r = net_ping_rtt(host.a[0], &ms);
        if (r > 0) {
            terminal_writestring("reply from ");
            put_addr(host.a[0]);
            terminal_writestring(": time=");
            print_uint32(ms);
            terminal_writestring(" ms\n");
        } else if (r == 0) {
            terminal_writestring("request timed out (or next hop unresolved)\n");
        } else {
            terminal_writestring("ping failed: no supported NIC or TX error\n");
            return;
        }
    }
}

void cmd_sconsole(const char* args) {
    uint8_t title_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    uint8_t label_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t value_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    
    if (!args || !*args) {
        terminal_writestring("Usage: sconsole --status\n");
        return;
    }
    
    if (strcmp(args, "--status") == 0) {
        terminal_setcolor(title_color);
        terminal_writestring("========================================\n");
        terminal_writestring("  Serial Console Status\n");
        terminal_writestring("========================================\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Port:           ");
        terminal_setcolor(value_color);
        terminal_writestring("COM1 (0x3F8)\n");
        
        terminal_setcolor(label_color);
        terminal_writestring("Status:         ");
        
        if (serial_is_initialized()) {
            terminal_setcolor(value_color);
            terminal_writestring("Initialized\n");
            
            terminal_setcolor(label_color);
            terminal_writestring("Baud Rate:      ");
            terminal_setcolor(value_color);
            terminal_writestring("115200\n");
            
            terminal_setcolor(label_color);
            terminal_writestring("Data Bits:      ");
            terminal_setcolor(value_color);
            terminal_writestring("8\n");
            
            terminal_setcolor(label_color);
            terminal_writestring("Parity:         ");
            terminal_setcolor(value_color);
            terminal_writestring("None\n");
            
            terminal_setcolor(label_color);
            terminal_writestring("Stop Bits:      ");
            terminal_setcolor(value_color);
            terminal_writestring("1\n");
            
            terminal_setcolor(label_color);
            terminal_writestring("QEMU:           ");
            terminal_setcolor(value_color);
            terminal_writestring("Use -serial stdio\n");
        } else {
            uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
            terminal_setcolor(error_color);
            terminal_writestring("Not initialized\n");
        }
        
        terminal_setcolor(title_color);
        terminal_writestring("========================================\n");
        
        terminal_setcolor(label_color);
    } else {
        uint8_t error_color = vga_entry_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK);
        terminal_setcolor(error_color);
        terminal_writestring("Unknown option: ");
        terminal_writestring(args);
        terminal_writestring("\n");
        terminal_setcolor(label_color);
        terminal_writestring("Usage: sconsole --status\n");
    }
}
