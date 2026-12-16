/* netconf, dhcp and nslookup. */
#include "../commands_internal.h"

void cmd_netconf(void) {
    const net_status_t* s = net_get_status();
    const net_config_t* c = net_get_config();
    if (s->driver == NET_DRIVER_NONE) { terminal_writestring("No network device\n"); return; }
    terminal_writestring("eth0   driver: ");
    terminal_writestring(net_driver_name(s->driver));
    terminal_writestring("\n       mac:     ");
    put_mac(s->mac);
    terminal_writestring("\n");
    if (!c->configured) { terminal_writestring("       not configured (try: dhcp)\n"); return; }
    terminal_writestring("       ip:      "); put_ip(c->ip);
    terminal_writestring(c->dhcp ? "  (DHCP)\n" : "  (static fallback)\n");
    terminal_writestring("       netmask: "); put_ip(c->mask);
    terminal_writestring("\n       gateway: "); put_ip(c->gateway);
    terminal_writestring("\n       dns:     "); put_ip(c->dns);
    if (c->dhcp) {
        terminal_writestring("\n       lease:   ");
        if (c->lease_left == 0xFFFFFFFFu) terminal_writestring("infinite");
        else { put_u32(c->lease_left); terminal_writestring(" s left"); }
    }
    terminal_writestring("\n");
}

void cmd_dhcp(void) {
    terminal_writestring("Requesting lease...\n");
    int r = net_dhcp_start();
    if (r == 1) { terminal_writestring("Lease acquired\n"); cmd_netconf(); }
    else if (r == 0) terminal_writestring("No DHCP server answered; configuration unchanged\n");
    else terminal_writestring("No supported network device\n");
}

void cmd_nslookup(const char* args) {
    if (!args || !*args) { terminal_writestring("Usage: nslookup <host>\n"); return; }
    uint32_t ip = 0;
    int r = net_dns_resolve(args, &ip);
    if (r == 1) {
        terminal_writestring(args);
        terminal_writestring(" -> ");
        put_ip(ip);
        terminal_writestring("\n");
    } else if (r == 0) {
        terminal_writestring("Could not resolve ");
        terminal_writestring(args);
        terminal_writestring("\n");
    } else {
        terminal_writestring("No supported network device\n");
    }
}
