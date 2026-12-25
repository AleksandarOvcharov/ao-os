/* netconf, dhcp and nslookup. */
#include "../commands_internal.h"
#include "netconfig.h"

static void say_wrong(void) {
    int line = net_settings_wrong();
    if (!line) return;
    terminal_writestring("netconf: /etc/network.cfg is wrong");
    if (line > 0) { terminal_writestring(" in line "); put_u32((uint32_t)line); }
    terminal_writestring(", and not used\n");
}

/* At boot, when the screen is the shell's. */
void netconf_start(void) { say_wrong(); }

static void put_left(uint32_t seconds) {
    if (seconds == NET6_FOREVER) { terminal_writestring("no end"); return; }
    put_u32(seconds);
    terminal_writestring(" s left");
}

static void print_ipv6(const net_config6_t* c) {
    if (!c->addr[0].state) terminal_writestring("       ipv6:    off\n");
    for (int i = 0; i < NET6_ADDRS; i++) {
        if (!c->addr[i].state) continue;
        terminal_writestring("       ipv6:    "); put_addr(c->addr[i].ip);
        terminal_writestring(c->addr[i].state == NET6_TRYING ? "  (checking)\n" : i == 0 ? "  (this network only)\n" : "  (");
        if (i && c->addr[i].state == NET6_READY) { put_left(c->addr[i].valid); terminal_writestring(")\n"); }
    }
    if (c->router_left) { terminal_writestring("       router:  "); put_addr(c->router); terminal_writestring("\n"); }
    if (c->dns_left) { terminal_writestring("       dns:     "); put_addr(c->dns); terminal_writestring("\n"); }
}

static void show(void) {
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
    terminal_writestring(c->dhcp ? "  (DHCP)\n" : c->guessed ? "  (static fallback)\n" : "  (fixed)\n");
    terminal_writestring("       netmask: "); put_ip(c->mask);
    terminal_writestring("\n       gateway: "); if (c->gateway) put_ip(c->gateway); else terminal_writestring("none");
    terminal_writestring("\n       dns:     ");
    net_addr_t dns;
    if (net_dns_fixed(&dns)) { put_addr(dns); terminal_writestring("  (fixed)"); }
    else if (c->dns) put_ip(c->dns);
    else terminal_writestring("none");
    if (c->dhcp) {
        terminal_writestring("\n       lease:   ");
        if (c->lease_left == 0xFFFFFFFFu) terminal_writestring("infinite");
        else { put_u32(c->lease_left); terminal_writestring(" s left"); }
    }
    terminal_writestring("\n");
    print_ipv6(net_get_config6());
}

void cmd_netconf(const char* args) {
    if (args && *args) {
        int reload = strcmp(args, "reload") == 0;
        if (!reload && strncmp(args, "ip ", 3) != 0 && strncmp(args, "dns ", 4) != 0 && strncmp(args, "ip6 ", 4) != 0) {
            terminal_writestring("Usage: netconf                              show what the network is\n"
                                 "       netconf ip dhcp                      set it, now and for later\n"
                                 "       netconf ip ADDRESS/BITS [GATEWAY]\n"
                                 "       netconf dns auto|ADDRESS\n"
                                 "       netconf ip6 auto|off\n"
                                 "       netconf reload                       read /etc/network.cfg again\n");
            return;
        }
        if (only_root()) return;
        const char* wrong = 0;
        if (reload) net_settings_reload();
        else wrong = net_settings_change(args);
        if (wrong) {
            terminal_writestring("netconf: ");
            terminal_writestring(wrong);
            terminal_writestring("\n");
            return;
        }
    }
    say_wrong();
    show();
}

void cmd_dhcp(void) {
    if (net_ip_fixed()) { terminal_writestring("The address is fixed (to change that: netconf ip dhcp)\n"); return; }
    terminal_writestring("Requesting lease...\n");
    int r = net_dhcp_start();
    if (r == 1) { terminal_writestring("Lease acquired\n"); show(); }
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
