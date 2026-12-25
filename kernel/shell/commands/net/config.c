/* netconf, dhcp and nslookup. */
#include "../commands_internal.h"

static void put_left(uint32_t seconds) {
    if (seconds == NET6_FOREVER) { terminal_writestring("no end"); return; }
    put_u32(seconds);
    terminal_writestring(" s left");
}

static void print_ipv6(const net_config6_t* c) {
    for (int i = 0; i < NET6_ADDRS; i++) {
        if (!c->addr[i].state) continue;
        terminal_writestring("       ipv6:    "); put_addr(c->addr[i].ip);
        terminal_writestring(c->addr[i].state == NET6_TRYING ? "  (checking)\n" : i == 0 ? "  (this network only)\n" : "  (");
        if (i && c->addr[i].state == NET6_READY) { put_left(c->addr[i].valid); terminal_writestring(")\n"); }
    }
    if (c->router_left) { terminal_writestring("       router:  "); put_addr(c->router); terminal_writestring("\n"); }
    if (c->dns_left) { terminal_writestring("       dns:     "); put_addr(c->dns); terminal_writestring("\n"); }
}

void cmd_netconf(void) {
    const net_status_t* s = net_get_status();
    const net_config_t* c = net_get_config();
    if (s->driver == NET_DRIVER_NONE) { terminal_writestring("No network device\n"); return; }
    terminal_writestring("eth0   driver: ");
    terminal_writestring(net_driver_name(s->driver));
    terminal_writestring("\n       mac:     ");
    put_mac(s->mac);
    terminal_writestring("\n");
    if (!c->configured) {
        terminal_writestring("       not configured (try: dhcp)\n");
        print_ipv6(net_get_config6());
        return;
    }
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
    print_ipv6(net_get_config6());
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
    net_host_t host;
    int r = net_dns_resolve(args, &host);
    if (r == 1) {
        for (int i = 0; i < host.n; i++) {
            terminal_writestring(args);
            terminal_writestring(" -> ");
            put_addr(host.a[i]);
            terminal_writestring("\n");
        }
    } else if (r == 0) {
        terminal_writestring("Could not resolve ");
        terminal_writestring(args);
        terminal_writestring("\n");
    } else {
        terminal_writestring("No supported network device\n");
    }
}
