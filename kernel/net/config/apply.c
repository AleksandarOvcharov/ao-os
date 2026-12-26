/* Doing what the settings say. */
#include "config_internal.h"
#include "klog.h"

/* QEMU user-mode networking defaults, used when no DHCP server answers at the start. */
static const net_config_t guess = { .ip = 0x0A00020F, .mask = 0xFFFFFF00, .gateway = 0x0A000202, .dns = 0x0A000203, .configured = 1, .guessed = 1 };

/* shortcut: nobody is asked whether the address is free; ask with ARP first (RFC 5227) if two computers get the same. */
static void use_fixed(void) {
    uint64_t fl = net_lock();
    dhcp_stop();
    net_cfg = (net_config_t){ .ip = net_settings.ip, .mask = net_settings.mask, .gateway = net_settings.gateway, .configured = 1 };
    net_unlock(fl);
    arp_send_announce();
}

const char* settings_apply(const net_settings_t* old) {
    const net_settings_t* s = &net_settings;
    const char* why = 0;
    if (net_status.driver == NET_DRIVER_NONE) return 0;
    if (!old || memcmp(old->dns.b, s->dns.b, sizeof s->dns.b) != 0) net_dns_forget();
    if (!old || old->no_ip6 != s->no_ip6) {
        if (s->no_ip6) ip6_stop();
        else ip6_start();
    }
    if (s->ip) {
        if (!old || old->ip != s->ip || old->mask != s->mask || old->gateway != s->gateway) use_fixed();
    } else if (!old || old->ip) {
        klog_info("Requesting IP configuration via DHCP...");
        if (net_dhcp_start() == 1) klog_info("DHCP lease acquired");
        else if (old) why = "no DHCP server answered, so the address stays until dhcp gets another";
        else {
            klog_warn("No DHCP answer - using 10.0.2.15/24 defaults");
            uint64_t fl = net_lock();
            net_cfg = guess;
            net_unlock(fl);
        }
    }
    return why;
}
