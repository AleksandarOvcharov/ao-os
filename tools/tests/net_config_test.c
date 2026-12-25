/* The settings of the network: lines as text and back, what they change, and a file that is wrong or cannot be written. */
#include "net_host_test.h"
#include "../../kernel/net/config/settings.c"
#include "../../kernel/net/config/file.c"
#include "../../kernel/net/config/apply.c"
#include "../../kernel/net/core/lines.c"

net_status_t net_status;
net_config_t net_cfg;
void klog_info(const char* m) { (void)m; }
void klog_warn(const char* m) { (void)m; }
uint32_t timer_get_ticks(void) { return 0; }
void fs_lock(void) {}
void fs_unlock(void) {}

static char file[2000];
static int size = -1, full;                  /* -1: there is none */
int fs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    (void)name;
    if (size < 0) return -1;
    uint32_t n = (uint32_t)size - offset < len ? (uint32_t)size - offset : len;
    if (n) memcpy(buffer, file + offset, n);
    return (int)n;
}
int fs_create(const char* name, const char* data, uint32_t n) {
    (void)name;
    if (full) return -1;
    memcpy(file, data, n);
    size = (int)n;
    return 0;
}

static int asked, stopped, announced, forgot, six, server = 1;
int net_dhcp_start(void) {
    asked++;
    if (server) net_cfg = (net_config_t){ .ip = 0x0A000209, .configured = 1, .dhcp = 1 };
    return server;
}
void dhcp_stop(void) { stopped++; }
void arp_send_announce(void) { announced++; }
void net_dns_forget(void) { forgot++; }
void ip6_start(void) { six++; }
void ip6_stop(void) { six = 0; }

static void put(const char* s) { size = (int)strlen(s); memcpy(file, s, (size_t)size); }
static int saved(const char* s) { return size == (int)strlen(s) && memcmp(file, s, (size_t)size) == 0; }

int main(void) {
    static const char* const bad[] = { "", "ip", "IP dhcp", "ip auto", "ip 10.0.0.1", "ip 10.0.0.1/", "ip 10.0.0.1/0", "ip 10.0.0.1/31", "ip 10.0.0.1/x", "ip 10.0.0/24",
        "ip fe80::1/24", "ip 0.0.0.1/24", "ip 127.0.0.1/8", "ip 224.0.0.1/24", "ip 255.255.255.255/24", "ip 10.0.0.0/24", "ip 10.0.0.255/24", "ip 10.0.0.1/24 10.0.0.1",
        "ip 10.0.0.1/24 10.0.1.1", "ip 10.0.0.1/24 10.0.0.0", "ip 10.0.0.1/24 10.0.0.255", "ip 10.0.0.1/24 fe80::1", "ip 10.0.0.1/24 x", "ip 10.0.0.1/24 10.0.0.2 x",
        "ip dhcp x", "dns", "dns x", "dns 0.0.0.0", "dns 127.0.0.1", "dns 239.1.1.1", "dns ff02::1", "dns ::", "dns ::1", "dns 1.1.1.1 1.0.0.1", "ip6", "ip6 on", "ip6 off now", "ipx off" };
    char out[200];
    net_settings_t s = {0}, before = {0};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        int ok = settings_parse(bad[i], &s) != 0 && memcmp(&s, &before, sizeof s) == 0;
        CHECK(ok);
        if (!ok) printf("  %s\n", bad[i]);
    }
    settings_print(&s, out, sizeof out);
    CHECK(strcmp(out, "ip dhcp\ndns auto\nip6 auto\n") == 0);
    CHECK(!settings_parse("ip\t192.168.1.5/30   192.168.1.6 ", &s) && s.mask == 0xFFFFFFFC && !settings_parse("dns 2001:db8::1", &s) && !settings_parse("ip6 off", &s));
    settings_print(&s, out, sizeof out);
    CHECK(strcmp(out, "ip 192.168.1.5/30 192.168.1.6\ndns 2001:db8::1\nip6 off\n") == 0);
    CHECK(!settings_parse("ip 10.1.2.3/1", &s) && s.mask == 0x80000000 && !s.gateway);
    s.ip = s.gateway = 0xDEDEDEDE; s.mask = 0xFFFFFFFC;
    memset(s.dns.b, 0xAA, 16);
    settings_print(&s, out, sizeof out);                        /* the longest there is */
    CHECK(strlen(out) < 100);

    /* No card: nothing to do. No file: everything by itself, and without a server a guess. */
    net_start();
    CHECK(!asked && !six && !net_cfg.configured);
    net_status.driver = NET_DRIVER_NE2000;
    server = 0;
    net_start();
    CHECK(asked == 1 && six == 1 && net_cfg.guessed && net_cfg.ip == 0x0A00020F && !net_ip_fixed());
    server = 1;

    /* Only what changes is done. */
    forgot = asked = 0;
    CHECK(net_settings_change("ip 192.168.1.5/24 192.168.1.1") == 0 && net_ip_fixed());
    CHECK(net_cfg.ip == 0xC0A80105 && net_cfg.mask == 0xFFFFFF00 && net_cfg.gateway == 0xC0A80101 && net_cfg.configured && !net_cfg.guessed && !net_cfg.dhcp && !net_cfg.dns);
    CHECK(stopped == 1 && announced == 1 && !asked && !forgot && six == 1);
    CHECK(saved("ip 192.168.1.5/24 192.168.1.1\ndns auto\nip6 auto\n"));
    net_addr_t dns;
    CHECK(!net_dns_fixed(&dns) && net_settings_change("dns 1.1.1.1") == 0 && net_dns_fixed(&dns) && net_to_v4(dns) == 0x01010101);
    CHECK(forgot == 1 && stopped == 1 && six == 1);
    CHECK(net_settings_change("ip6 off") == 0 && !six && net_settings_change("ip6 off") == 0 && net_settings_change("ip6 auto") == 0 && six == 1);
    CHECK(net_settings_change("ip dhcpp") != 0 && net_cfg.ip == 0xC0A80105 && saved("ip 192.168.1.5/24 192.168.1.1\ndns 1.1.1.1\nip6 auto\n"));
    server = 0;
    CHECK(net_settings_change("ip dhcp") != 0 && net_cfg.ip == 0xC0A80105 && !net_ip_fixed() && saved("ip dhcp\ndns 1.1.1.1\nip6 auto\n"));
    server = 1;
    full = 1;
    CHECK(net_settings_change("ip 10.0.0.7/8") != 0 && net_cfg.ip == 0x0A000007 && !net_cfg.gateway);
    full = 0;
    CHECK(net_settings_change("ip dhcp") == 0 && net_cfg.dhcp);

    /* The file: comments, other line ends, nothing at the end; what it does not say is by itself. */
    put("# mine\r\n\r\n  ip 10.0.0.8/8\r\nip6 off");
    asked = 0;
    CHECK(net_settings_reload() == 0 && net_cfg.ip == 0x0A000008 && !six && !net_dns_fixed(&dns) && !asked);

    /* A wrong one changes nothing, and is not written over. */
    put("ip dhcp\nip6 autto\n");
    CHECK(net_settings_reload() == 2 && net_settings_wrong() == 2 && net_cfg.ip == 0x0A000008 && !asked && !six);
    CHECK(net_settings_change("ip6 auto") != 0 && !six && saved("ip dhcp\nip6 autto\n"));
    memset(file, '\n', sizeof file); size = 1024;
    CHECK(net_settings_reload() == -1);
    put("ip dhcp\n"); file[3] = 0;
    CHECK(net_settings_reload() == -1);
    size = -1;
    CHECK(net_settings_reload() == 0 && net_cfg.dhcp && asked == 1 && six == 1 && !net_settings_wrong());
    REPORT("net_config");
}
