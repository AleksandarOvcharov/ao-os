/* The firewall: rules as text, which one decides, answers to what went out, and a file that is wrong. */
#include "net_host_test.h"
#include "../../kernel/net/firewall/filter.c"
#include "../../kernel/net/firewall/rule.c"
#include "../../kernel/net/firewall/file.c"
#include "../../kernel/net/core/lines.c"

static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ticks; }
void fs_lock(void) {}
void fs_unlock(void) {}

static char file[5000];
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

static int load(const char* text) {
    size = (int)strlen(text);
    memcpy(file, text, (size_t)size);
    return firewall_load();
}

static net_addr_t ip(const char* s) {
    net_addr_t a = {{0}};
    CHECK(net_parse_addr(s, &a));
    return a;
}

/* The rule is understood, and written like this. */
static int same(const char* rule, const char* written) {
    fw_rule_t r, again;
    char line[FIREWALL_LINE], twice[FIREWALL_LINE];
    if (fw_parse(rule, &r)) return 0;
    fw_print(&r, line);
    if (fw_parse(line, &again)) return 0;
    fw_print(&again, twice);
    if (strcmp(line, written) != 0) printf("  %s\n", line);
    return strcmp(line, written) == 0 && strcmp(line, twice) == 0;
}

int main(void) {
    static const char* const bad[] = { "", "allow", "Allow in", "allow inn", "deny in tcp udp", "deny in port", "deny in port 0", "deny in port 65536",
        "deny in port 80-", "deny in port -80", "deny in port 90-80", "deny in port 8 port 9", "deny in port 99999999999999999999", "deny in to 1.2.3.4",
        "deny out from 1.2.3.4", "deny in from", "deny in from 1.2.3", "deny in from 1.2.3.4/33", "deny in from 1.2.3.4/", "deny in from 1.2.3.4/x",
        "deny in from ::1/129", "deny in from 1.2.3.4 from 1.2.3.5", "deny in ping port 80", "deny in nonsense", "deny in tcp # why",
        "deny in from 0000:0000:0000:0000:0000:0000:0000:0000:0000:0000:0000:0001" };
    fw_rule_t r;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) { CHECK(fw_parse(bad[i], &r) != 0); if (!fw_parse(bad[i], &r)) printf("  %s\n", bad[i]); }

    CHECK(same("deny in", "deny in"));
    CHECK(same("  allow   in\ttcp  port 80 ", "allow in tcp port 80"));
    CHECK(same("allow in from 10.0.2.0/24 port 1000-2000 udp", "allow in udp port 1000-2000 from 10.0.2.0/24"));
    CHECK(same("deny out to [2001:DB8::1]", "deny out to 2001:db8::1"));
    CHECK(same("deny out ping to fe80::/10", "deny out ping to fe80::/10"));
    CHECK(same("deny in from 10.1.2.3/32", "deny in from 10.1.2.3") && same("deny in from 10.1.2.3/0", "deny in from 10.1.2.3/0"));
    CHECK(same("allow out tcp port 10000-20000 to 1111:2222:3333:4444:5555:6666:7777:8888/127", "allow out tcp port 10000-20000 to 1111:2222:3333:4444:5555:6666:7777:8888/127"));

    /* No file: everything as if there were no firewall. */
    CHECK(firewall_load() == 0 && fw_in(FW_TCP, ip("9.9.9.9"), 80) && fw_out(FW_PING, ip("::1"), 0));

    /* The first that fits decides. */
    CHECK(load("# web, but not for that one\r\n\n  deny in from 10.0.2.9\r\nallow in tcp port 80-81 from 10.0.2.0/23\ndeny in\ndeny out udp port 53 to 8.8.8.8\n") == 0);
    CHECK(fw_in(FW_TCP, ip("10.0.2.1"), 80) && fw_in(FW_TCP, ip("10.0.3.255"), 81));
    CHECK(!fw_in(FW_TCP, ip("10.0.2.9"), 80) && !fw_in(FW_TCP, ip("10.0.4.1"), 80) && !fw_in(FW_TCP, ip("fe80::1"), 80));
    CHECK(!fw_in(FW_TCP, ip("10.0.2.1"), 79) && !fw_in(FW_TCP, ip("10.0.2.1"), 82) && !fw_in(FW_UDP, ip("10.0.2.1"), 80) && !fw_in(FW_PING, ip("10.0.2.1"), 0));
    CHECK(fw_out(FW_TCP, ip("8.8.8.8"), 53) && !fw_out(FW_UDP, ip("8.8.8.8"), 53) && fw_out(FW_UDP, ip("8.8.8.8"), 54) && fw_out(FW_UDP, ip("8.8.4.4"), 53));
    char line[FIREWALL_LINE];
    uint32_t used;
    CHECK(firewall_rule(2, line, &used) && used == 2 && strcmp(line, "allow in tcp port 80-81 from 10.0.2.0/23") == 0);
    CHECK(firewall_rule(0, line, &used) && used == 3 && !firewall_rule(5, line, &used));

    /* Every kind of prefix. */
    CHECK(load("deny in from 128.0.0.0/1\ndeny in from 2000::/3\ndeny in from fe80::8/125\n") == 0);
    CHECK(!fw_in(FW_TCP, ip("200.1.1.1"), 1) && fw_in(FW_TCP, ip("127.1.1.1"), 1) && !fw_in(FW_TCP, ip("3fff::1"), 1) && fw_in(FW_TCP, ip("4000::1"), 1));
    CHECK(!fw_in(FW_TCP, ip("fe80::f"), 1) && fw_in(FW_TCP, ip("fe80::10"), 1) && fw_in(FW_TCP, ip("fe80::7"), 1));
    CHECK(load("deny in from ::/0\n") == 0 && !fw_in(FW_TCP, ip("fe80::7"), 1) && fw_in(FW_TCP, ip("1.2.3.4"), 1));
    CHECK(load("deny in from 1.1.1.1/0\n") == 0 && fw_in(FW_TCP, ip("fe80::7"), 1) && !fw_in(FW_TCP, ip("1.2.3.4"), 1));

    /* Answers come in, only from there, only to that port, and only for a minute. */
    CHECK(load("deny in\ndeny out udp port 99\n") == 0);
    CHECK(!fw_in_udp(5000, ip("8.8.8.8"), 53) && fw_out_udp(5000, ip("8.8.8.8"), 53) && fw_in_udp(5000, ip("8.8.8.8"), 53));
    CHECK(!fw_in_udp(5000, ip("8.8.8.8"), 54) && !fw_in_udp(5001, ip("8.8.8.8"), 53) && !fw_in_udp(5000, ip("8.8.8.9"), 53));
    CHECK(!fw_out_udp(5000, ip("8.8.8.8"), 99) && !fw_in_udp(5000, ip("8.8.8.8"), 99));
    ticks += TALK_TICKS;
    CHECK(!fw_in_udp(5000, ip("8.8.8.8"), 53));
    for (int i = 0; i < TALKS + 3; i++) { ticks++; CHECK(fw_out_udp((uint16_t)(6000 + i), ip("8.8.8.8"), 53)); CHECK(fw_out_udp(6000 + TALKS + 2, ip("8.8.8.8"), 53)); }
    CHECK(!fw_in_udp(6000, ip("8.8.8.8"), 53) && fw_in_udp(6000 + TALKS + 2, ip("8.8.8.8"), 53) && fw_in_udp(6010, ip("8.8.8.8"), 53));
    CHECK(fw_in_udp(68, ip("10.0.2.2"), 67) && load("deny out\n") == 0 && fw_out_udp(68, ip("10.0.2.2"), 67));

    /* Changing them. */
    CHECK(load("# mine\nallow in tcp port 80\n") == 0);
    CHECK(!firewall_add(2, "deny in") && !firewall_add(1, "deny in from 1.2.3.4") && !firewall_add(3, "allow in ping"));
    file[size] = '\0';
    CHECK(strcmp(file, "deny in from 1.2.3.4\nallow in tcp port 80\nallow in ping\ndeny in\n") == 0);
    CHECK(firewall_add(6, "deny in") && firewall_add(0, "deny in") && firewall_add(1, "deny") && firewall_remove(0) && firewall_remove(5));
    CHECK(!firewall_remove(1) && !firewall_remove(3) && firewall_load() == 0 && fw_rules.n == 2 && fw_in(FW_TCP, ip("1.2.3.4"), 80));
    full = 1;
    CHECK(firewall_add(1, "deny in") && !fw_in(FW_TCP, ip("1.2.3.4"), 80));      /* not saved, but it holds */
    full = 0;
    while (fw_rules.n < FIREWALL_RULES)
        CHECK(!firewall_add(1, "allow out tcp port 10000-20000 to 1111:2222:3333:4444:5555:6666:7777:8888/127"));
    CHECK(firewall_add(1, "deny in") && firewall_load() == 0 && fw_rules.n == FIREWALL_RULES);

    /* A wrong file: nothing comes in, answers do, and it is not written over. */
    CHECK(load("allow in\n\nalow in tcp port 80\n") == 3 && firewall_broken());
    CHECK(!fw_in(FW_TCP, ip("1.2.3.4"), 80) && fw_out_udp(5000, ip("8.8.8.8"), 53) && fw_in_udp(5000, ip("8.8.8.8"), 53));
    CHECK(firewall_add(1, "allow in") && firewall_remove(1) && file[0] == 'a');
    memset(file, '\n', sizeof file);
    size = 4096;
    CHECK(firewall_load() == -1 && firewall_broken());
    size = 4095;
    CHECK(firewall_load() == 0 && fw_rules.n == 0);
    file[7] = '\0';
    CHECK(firewall_load() == -1);
    size = 0;
    CHECK(firewall_load() == 0 && !firewall_broken());
    REPORT("net_firewall");
}
