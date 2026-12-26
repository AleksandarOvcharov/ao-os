/* The network with damaged and forged input: frames for the whole stack while programs use it, answers of DNS, DHCP and
 * web servers, and lines of the settings files. Anything may be refused, but nothing may crash, hang, read behind what
 * arrived, or answer whom it must not. Best with the compiler's memory checkers. Usage: net_damage [rounds] */
#include "net_host_test.h"
#include "../../kernel/net/firewall/firewall_internal.h"
#include "../../kernel/net/config/config_internal.h"
#include "../../kernel/net/dhcp/dhcp_internal.h"
#include "../../kernel/net/dns/dns_internal.h"
#include "../../kernel/net/http/http_parse.h"
#include "../../kernel/net/ip6/ip6_internal.h"
#include "../../kernel/net/transport/tcp/tcp_internal.h"

net_status_t net_status;
net_config_t net_cfg;
net_config6_t net_cfg6;

#define ME 0x0A00020Fu                        /* 10.0.2.15/24 */

static uint32_t round_no;
#define MUST(cond) do { if (!(cond)) { printf("FAIL %s:%d: round %u: %s\n", __FILE__, __LINE__, (unsigned)round_no, #cond); exit(1); } } while (0)

static uint32_t rnd(uint32_t n) {             /* 0 to n - 1 */
    static uint32_t x = 2463534242u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return (x >> 3) % n;
}

static void damage(uint8_t* p, uint32_t len, uint32_t most) {
    static const uint8_t nasty[] = {0, 1, 0x7F, 0x80, 0xFF};
    for (uint32_t n = rnd(most + 1); n && len; n--) p[rnd(len)] = rnd(2) ? nasty[rnd(5)] : (uint8_t)rnd(256);
}

/* A copy with nothing behind it that could be read unnoticed. */
static uint8_t* alone(const void* p, uint32_t len) {
    uint8_t* copy = malloc(len ? len : 1);
    if (len) memcpy(copy, p, len);
    return copy;
}

/* ── What the stack stands on ─────────────────────────────────────────── */
static uint32_t ticks;
uint32_t timer_get_ticks(void) { return ++ticks / 4; }
void fs_lock(void) {}
void fs_unlock(void) {}
static char file[5000];
static uint32_t file_size;
int fs_read_at(const char* name, uint32_t offset, char* buffer, uint32_t len) {
    (void)name;
    uint32_t n = file_size - offset < len ? file_size - offset : len;
    if (n) memcpy(buffer, file + offset, n);
    return (int)n;
}
int fs_create(const char* name, const char* data, uint32_t n) { (void)name; (void)data; (void)n; return 0; }

static int receiving, closed;                 /* closed: the firewall lets nothing in, and nothing is open */
int net_in_poll(void) { return receiving; }

static uint32_t sent, answers;
int net_send_packet(const uint8_t* f, uint16_t len) {
    uint16_t type = net_read16(f + 12);
    const uint8_t* ip = f + 14;
    sent++;
    MUST(len >= 42 && len <= NET_MAX_FRAME);
    if (type == ETH_TYPE_ARP) return 0;
    if (type == ETH_TYPE_IPV4) {
        uint32_t dst = net_read32(ip + 16);
        uint16_t n = (uint16_t)(len - 34);
        MUST(net_csum(ip, 20) == 0 && net_read16(ip + 2) == len - 14 && net_read32(ip + 12) == ME);
        MUST(ip[9] == IP_PROTO_ICMP ? net_csum(ip + 20, n) == 0 : net_l4_csum(net_v4(ME), net_v4(dst), ip[9], ip + 20, n) == 0);
        /* One frame to everyone, with a forged sender, must not make everyone answer to everyone. */
        if (receiving) { answers++; MUST(dst && dst != 0xFFFFFFFFu && dst != (ME | 0xFF) && dst >> 28 < 14); }
        if (closed && receiving) MUST(!"an answer although nothing may come in");
        return 0;
    }
    MUST(type == ETH_TYPE_IPV6 && len >= 62 && net_read16(ip + 4) == len - 54);
    net_addr_t src, dst;
    memcpy(src.b, ip + 8, 16);
    memcpy(dst.b, ip + 24, 16);
    int options = ip[6] == 0 ? 8 : 0;
    uint8_t proto = options ? ip[40] : ip[6], kind = proto == IP_PROTO_ICMPV6 ? ip[40 + options] : 0;
    int finding = kind == 133 || kind == 135 || kind == 136 || kind == 143;
    MUST(net_l4_csum(src, dst, proto, ip + 40 + options, (uint16_t)(len - 54 - options)) == 0);
    MUST(!net_addr_none(dst) && !net_is_v4(dst) && !ip6_multicast(src));
    MUST(net_addr_none(src) ? kind == 135 || kind == 143 : ip6_slot(src) >= 0 || proto == IP_PROTO_TCP);
    if (receiving && !finding) {
        answers++;
        MUST(!ip6_multicast(dst));
        if (closed) MUST(!"an answer although nothing may come in");
    }
    return 0;
}

/* ── Frames ───────────────────────────────────────────────────────────── */
static net_addr_t text_addr(const char* s) { net_addr_t a = {{0}}; MUST(net_parse_addr(s, &a)); return a; }

static net_addr_t someone(int six) {
    static const uint32_t four[] = {0x0A000202, 0x0A000202, 0x0A000202, 0x0A000209, 0x08080808, 0xFFFFFFFF, 0x0A0002FF, 0xE0000001, 0, 0x7F000001, ME};
    static const char* const others[] = {"fe80::2", "fe80::2", "fe80::2", "2001:db8::9", "2001:db8:1::9", "::", "ff02::1", "::1", "::ffff:10.0.2.2"};
    if (!six) return net_v4(four[rnd(11)]);
    uint32_t i = rnd(10);
    return i < 9 ? text_addr(others[i]) : net_cfg6.addr[rnd(NET6_ADDRS)].ip;
}

static net_addr_t us(int six) {
    if (!six) return net_v4(rnd(8) ? ME : rnd(2) ? 0xFFFFFFFFu : ME | 0xFF);
    net_addr_t a = net_cfg6.addr[rnd(3) ? 0 : rnd(NET6_ADDRS)].ip;
    return rnd(4) ? a : rnd(2) ? ip6_group_of(a) : text_addr("ff02::1");
}

static void put16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t* p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }

/* For a connection that exists, if there is one: with numbers it may believe. */
static uint32_t tcp(uint8_t* t, net_addr_t* src, net_addr_t* dst) {
    static const uint8_t flags[] = {TCP_FLAG_SYN, TCP_FLAG_ACK, TCP_FLAG_ACK, TCP_FLAG_ACK, TCP_FLAG_ACK | TCP_FLAG_PSH, TCP_FLAG_ACK | TCP_FLAG_FIN, TCP_FLAG_SYN | TCP_FLAG_ACK, TCP_FLAG_RST, TCP_FLAG_RST | TCP_FLAG_ACK};
    const tcp_conn_t* c = &tcp_conns[rnd(TCP_MAX_CONNS)];
    uint32_t options = rnd(3) ? 0 : 4 * rnd(11), data = rnd(3) ? rnd(1400 - 20 - options) : 0;
    for (uint32_t i = 0; i < 20 + options + data; i++) t[i] = (uint8_t)rnd(256);
    put16(t, 1024 + rnd(8)); put16(t + 2, rnd(4) ? 80 : 81);
    t[12] = (uint8_t)((20 + options) / 4 << 4);
    t[13] = flags[rnd(9)];
    put16(t + 14, rnd(4) ? 8000 : rnd(3));
    if (options >= 4 && rnd(2)) { t[20] = 2; t[21] = 4; put16(t + 22, rnd(2) ? 1400 : rnd(100)); }
    if (c->in_use && rnd(8)) {
        *src = c->remote; *dst = c->local;
        put16(t, c->remote_port); put16(t + 2, c->local_port);
        put32(t + 4, c->rcv_nxt + (rnd(4) ? 0 : rnd(3000) - 1500));
        put32(t + 8, rnd(4) ? c->snd_una + rnd(c->snd_max - c->snd_una + 1) : rnd(8) ? c->snd_max + rnd(9) - 4 : c->snd_una + 0x80000000u);
        if (c->state == TCP_SYN_SENT && rnd(2)) { t[13] = TCP_FLAG_SYN | TCP_FLAG_ACK; put32(t + 8, c->snd_nxt); }
    }
    return 20 + options + data;
}

static uint32_t icmp6(uint8_t* m) {
    static const uint8_t kinds[] = {1, 128, 129, 130, 134, 134, 135, 135, 136, 136, 2};
    uint32_t len = 8 + rnd(60), kind = kinds[rnd(11)];
    m[0] = (uint8_t)kind;
    if (kind == 128 && !rnd(8)) len = 1400 + rnd(61);
    if (kind == 1) {                                         /* with the packet that did not arrive */
        const tcp_conn_t* c = &tcp_conns[rnd(TCP_MAX_CONNS)];
        m[14] = IP_PROTO_TCP;
        memcpy(m + 32, c->remote.b, 16);
        put16(m + 48, c->local_port); put16(m + 50, c->remote_port); put32(m + 52, c->iss);
        len = 48 + rnd(20);
    }
    if (kind != 134 && kind != 135 && kind != 136) return len;
    uint32_t at = kind == 134 ? 16 : 24;
    if (kind == 134) put16(m + 6, rnd(3) ? 1800 : 0);
    else { net_addr_t target = rnd(3) ? net_cfg6.addr[rnd(NET6_ADDRS)].ip : someone(1); memcpy(m + 8, target.b, 16); }
    for (uint32_t n = rnd(5); n; n--) {
        static const uint8_t options[][2] = {{1, 1}, {2, 1}, {3, 4}, {3, 4}, {25, 3}, {5, 1}, {200, 9}};
        const uint8_t* o = options[rnd(7)];
        net_addr_t a = someone(1);
        m[at] = o[0]; m[at + 1] = o[1];
        if (o[0] == 3) {
            m[at + 2] = 64; m[at + 3] = rnd(4) ? 0xC0 : (uint8_t)rnd(256);
            put32(m + at + 4, rnd(2) ? 7201 : rnd(20)); put32(m + at + 8, rnd(20));
            memcpy(m + at + 16, a.b, 16);
        }
        if (o[0] == 25) { put32(m + at + 4, 600); memcpy(m + at + 8, a.b, 16); }
        at += o[1] * 8u;
    }
    return rnd(4) ? at : rnd(at + 1);
}

static uint32_t udp(uint8_t* u) {
    static const uint16_t ports[] = {53, 68, 7000, 7000, 9};
    uint32_t len = 8 + (rnd(4) ? rnd(100) : rnd(1453));
    put16(u, rnd(2) ? 53 : rnd(65536)); put16(u + 2, ports[rnd(5)]); put16(u + 4, len);
    return len;
}

static void receive(void) {
    uint8_t f[1700], *p;
    memset(f, 0, sizeof f);
    int six = rnd(2) != 0;
    uint32_t what = rnd(10), len, head = six ? 54 : 34;
    net_addr_t src = someone(six), dst = us(six);
    memcpy(f, net_status.mac, 6);
    f[6] = 2; f[11] = (uint8_t)rnd(8);

    if (what == 0) {
        put16(f + 12, ETH_TYPE_ARP); put16(f + 14, 1); put16(f + 16, ETH_TYPE_IPV4); f[18] = 6; f[19] = 4;
        put16(f + 20, 1 + rnd(2));
        put32(f + 28, net_to_v4(someone(0))); put32(f + 38, net_to_v4(us(0)));
        damage(f + 14, 28, 2);
        len = 42;
    } else {
        uint8_t proto = what < 4 ? IP_PROTO_TCP : what < 6 ? IP_PROTO_UDP : six ? IP_PROTO_ICMPV6 : IP_PROTO_ICMP;
        if (rnd(5) == 0) head += 4 * rnd(six ? 17 : 11);     /* options, and headers in between */
        p = f + head;
        if (proto == IP_PROTO_TCP) len = tcp(p, &src, &dst);
        else if (proto == IP_PROTO_UDP) len = udp(p);
        else if (six) len = icmp6(p);
        else { len = 8 + (rnd(8) ? rnd(60) : 1400 + rnd(61)); p[0] = rnd(4) ? 8 : 0; }
        if (!six && net_is_v4(dst) == 0) six = 1;            /* the connection was of the other kind */
        else if (six && net_is_v4(dst)) six = 0;
        if (rnd(3) == 0) damage(p, len, 3);
        uint16_t c;
        uint32_t at = proto == IP_PROTO_TCP ? 16 : proto == IP_PROTO_UDP ? 6 : 2;
        if (len >= at + 2 && rnd(20)) {
            memset(p + at, 0, 2);
            c = proto == IP_PROTO_ICMP ? net_csum(p, len) : net_l4_csum(src, dst, proto, p, (uint16_t)len);
            memcpy(p + at, &c, 2);
        }
        uint8_t* ip = f + 14;
        if (six && head >= 54) {
            uint32_t between = head - 54;
            uint8_t* next = ip + 6;
            put16(f + 12, ETH_TYPE_IPV6);
            ip[0] = 0x60; put16(ip + 4, between + len); ip[7] = rnd(6) ? 255 : 64;
            memcpy(ip + 8, src.b, 16); memcpy(ip + 24, dst.b, 16);
            for (uint8_t* h = ip + 40; h + 8 <= p; h += 8) { *next = (uint8_t)(rnd(3) ? 0 : rnd(2) ? 60 : 43); next = h; }
            *next = proto;
        } else {
            put16(f + 12, ETH_TYPE_IPV4);
            ip[0] = (uint8_t)(0x40 | (head - 14) / 4 % 16); put16(ip + 2, head - 14 + len); ip[8] = 64; ip[9] = proto;
            put32(ip + 12, net_to_v4(src)); put32(ip + 16, net_to_v4(dst));
        }
        if (rnd(6) == 0) damage(ip, head - 14, 2);
        if (f[12] == 0x08 && rnd(20)) { put16(ip + 10, 0); c = net_csum(ip, (ip[0] & 15) * 4u); memcpy(ip + 10, &c, 2); }
        len += head;
    }
    if (rnd(12) == 0) len = 14 + rnd(len - 13);

    uint8_t* frame = alone(f, len);
    uint16_t type = net_read16(frame + 12);
    receiving = 1;
    if (type == ETH_TYPE_ARP) arp_input(frame, (uint16_t)len);
    else if (type == ETH_TYPE_IPV4) ip_input(frame, (uint16_t)len);
    else ip6_input(frame, (uint16_t)len);
    receiving = 0;
    free(frame);
}

/* Whoever waits receives; also in the middle of sending. */
int net_poll(void) {
    if (receiving || rnd(2)) return 0;
    receive();
    return 1;
}

/* ── Programs that use it meanwhile ───────────────────────────────────── */
static uint32_t accepted, opened, received, datagrams;

static void use(void) {
    static uint8_t data[3000], in[3000];
    int h = (int)rnd(TCP_MAX_CONNS);
    int mine = tcp_conns[h].in_use && tcp_conns[h].listener < 0 && !tcp_conns[h].closing;
    int r;
    switch (rnd(12)) {
    case 0: case 1: r = net_tcp_accept(0, 1); accepted += r >= 0; break;
    case 2: if (!closed) { r = net_tcp_start(someone((int)rnd(2)), 80, 1); opened += r >= 0; } break;
    case 3: case 4: if (mine) net_tcp_queue(h, data, 1 + rnd(sizeof data)); break;
    case 5: if (mine && !rnd(20)) net_tcp_write(h, data, 1 + rnd(sizeof data)); break;
    case 6: case 7: case 8: if (mine && (r = net_tcp_read(h, in, 1 + rnd(sizeof in), 0)) > 0) received += (uint32_t)r; break;
    case 9: if (mine && (tcp_conns[h].state == TCP_CLOSED || !rnd(4))) net_tcp_release(h); break;
    case 10: {
        net_addr_t from; uint16_t port;
        uint8_t* room = malloc(700);
        r = udp_recv(0, room, 700, &from, &port, 0);
        MUST(r >= 0 && r <= 700);
        datagrams += r > 0;
        free(room);
        if (!closed) udp_send_from(7000, someone((int)rnd(2)), 53, data, (uint16_t)rnd(1500));
        break;
    }
    default: tcp_tick(); for (int i = 0; i < TIMER_HZ; i++) ip6_tick();
    }
}

static void look(void) {
    for (int i = 0; i < TCP_MAX_CONNS; i++) {
        const tcp_conn_t* c = &tcp_conns[i];
        if (!c->in_use) continue;
        MUST(c->rx_count <= TCP_RX_SIZE && (c->rx_tail + c->rx_count) % TCP_RX_SIZE == c->rx_head && c->mss >= 64 && c->mss <= tcp_mss(c->remote));
        MUST(seq_le(c->snd_una, c->snd_max) && seq_le(c->snd_nxt, c->snd_max));
        MUST(!c->queued || (c->send.end - c->send.base <= TCP_TX_SIZE && c->send.acked - c->send.base <= c->send.end - c->send.base));
    }
    MUST(ip6_link_local(net_cfg6.addr[0].ip) && net_cfg6.addr[0].state);
    for (int i = 0; i < NET6_ADDRS; i++) MUST(!net_cfg6.addr[i].state || !(ip6_multicast(net_cfg6.addr[i].ip) || net_is_v4(net_cfg6.addr[i].ip) || net_addr_none(net_cfg6.addr[i].ip)));
}

static void rules(const char* text) {
    file_size = (uint32_t)strlen(text);
    memcpy(file, text, file_size);
    MUST(firewall_load() == 0);
}

static void frames(uint32_t rounds) {
    net_status.driver = NET_DRIVER_NE2000;
    memcpy(net_status.mac, "\x52\x54\0\x12\x34\x56", 6);
    net_cfg = (net_config_t){ .ip = ME, .mask = 0xFFFFFF00u, .gateway = 0x0A000202, .configured = 1 };
    ip6_start();
    MUST(udp_bind(7000) == 0 && net_tcp_listen(80, 1) == 0);
    for (round_no = 0; round_no < rounds; round_no++) {
        if (round_no % 2000 == 0) {
            closed = round_no / 2000 % 4 == 3;
            for (int i = 0; closed && i < TCP_MAX_CONNS; i++) if (tcp_conns[i].in_use) tcp_abort(&tcp_conns[i]);
            rules(closed ? "deny in" : rnd(2) ? "" : "deny in tcp from 8.8.8.8\nallow in udp port 7000-7001\ndeny in udp\ndeny in ping from fe80::/10\ndeny out tcp to 2001:db8:1::/48\n");
        }
        receive();
        if (rnd(4) == 0) use();
        look();
    }
    /* Otherwise the test has only shown that everything is refused. */
    CHECK(answers > rounds / 50 && accepted > rounds / 1000 && opened > rounds / 1000 && received > rounds && datagrams > rounds / 1000);
    printf("  %u answers, %u connections in and %u out, %u bytes and %u datagrams\n", (unsigned)answers, (unsigned)accepted, (unsigned)opened, (unsigned)received, (unsigned)datagrams);
}

/* ── Lines of text ────────────────────────────────────────────────────── */
static char* line(void) {
    static const char* const words[] = {"allow", "deny", "in", "out", "tcp", "udp", "ping", "port", "from", "to", "1", "80", "1-65535", "65535-65535", "65536", "0", "-", "80-",
        "10.0.2.2", "10.0.2.0/24", "255.255.255.255/32", "0.0.0.0", "0.0.0.0/0", "::ffff:0:0/0", "::ffff:0:0", "::ffff:1.2.3.4/32", "::/0", "fe80::/10", "[fe80::1]", "[]", "[", "::", "1:2:3:4:5:6:7:8/127",
        "2001:db8:aaaa:bbbb:cccc:dddd:eeee:ffff/128", "ip", "dns", "ip6", "dhcp", "auto", "off", "192.168.1.5/24", "192.168.1.1", "99999999999999999999", "::1.2.3.4", "1::", "::ffff:255.255.255.255/0"};
    static char s[300];
    uint32_t n = 0, start = rnd(4);
    if (start < 2) n = (uint32_t)snprintf(s, sizeof s, "%s %s ", words[rnd(2)], words[2 + rnd(2)]);
    if (start == 2) n = (uint32_t)snprintf(s, sizeof s, "%s ", words[34 + rnd(3)]);
    for (uint32_t i = rnd(7); i; i--) n += (uint32_t)snprintf(s + n, sizeof s - n, "%s%s", words[rnd(sizeof words / sizeof *words)], rnd(9) ? " " : "\t ");
    if (rnd(3) == 0) damage((uint8_t*)s, n, 2);
    s[n] = '\0';
    return (char*)alone(s, (uint32_t)strlen(s) + 1);
}

static uint32_t texts(uint32_t rounds) {
    uint32_t taken = 0;
    for (round_no = 0; round_no < rounds; round_no++) {
        char* s = line();
        fw_rule_t r, again;
        if (!fw_parse(s, &r)) {
            char out[FIREWALL_LINE];
            taken++;
            fw_print(&r, out);
            if (fw_parse(out, &again) || r.deny != again.deny || r.out != again.out || r.what != again.what || r.bits != again.bits ||
                r.first != again.first || r.last != again.last || !net_addr_eq(r.addr, again.addr)) { printf("  '%s' is written as '%s'\n", s, out); MUST(!"the same rule again"); }
        }
        net_settings_t set = {.ip = 0}, back;
        if (!settings_parse(s, &set)) {
            char out[200], *at = out;
            taken++;
            settings_print(&set, out, sizeof out);
            memset(&back, 0xFF, sizeof back);
            for (int i = 0; i < 3; i++) {
                char* end = at;
                while (*end != '\n') end++;
                *end = '\0';
                MUST(!settings_parse(at, &back));
                at = end + 1;
            }
            MUST(set.ip == back.ip && set.mask == back.mask && set.gateway == back.gateway && set.no_ip6 == back.no_ip6 && net_addr_eq(set.dns, back.dns));
        }
        net_addr_t a, b;
        const char* word = s;
        while (*word) {
            char w[NET_WORD], out[NET_ADDR_TEXT];
            net_word(&word, w);
            if (!net_parse_addr(w, &a)) continue;
            net_addr_text(a, out);
            if (!net_parse_addr(out, &b) || !net_addr_eq(a, b)) { printf("  '%s' is written as '%s'\n", w, out); MUST(!"the same address again"); }
        }
        free(s);
        if (round_no % 16) continue;                        /* a whole file, also one that is too long */
        for (file_size = 0; file_size < sizeof file - 300 && rnd(40);) {
            s = line();
            uint32_t n = (uint32_t)strlen(s);
            memcpy(file + file_size, s, n);
            file_size += n;
            file[file_size++] = rnd(30) ? '\n' : '\0';
            free(s);
        }
        int wrong = firewall_load();
        MUST(firewall_broken() == (wrong != 0) && fw_rules.n <= FIREWALL_RULES);
    }
    return taken;
}

/* ── Answers of servers ───────────────────────────────────────────────── */
static uint32_t body_bytes;
static void sink(void* ctx, const uint8_t* d, uint32_t n) { (void)ctx; while (n--) body_bytes += *d++ | 1; }
static void cookie(const char* s) { body_bytes += (uint32_t)strlen(s); }

static uint32_t servers(uint32_t rounds) {
    static const char* const pages[] = {
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nSet-Cookie: a=b\r\nTransfer-Encoding: chunked\r\n\r\n5;x=y\r\nhello\r\n1a\r\nabcdefghijklmnopqrstuvwxyz\r\n0\r\n\r\n",
        "HTTP/1.1 301 Moved\r\nLocation: https://[2001:db8::1]:8443/there?a=b\r\nContent-Length: 12\r\n\r\nhello, world",
        "HTTP/1.0 404 Not Found\r\nContent-Length: 999999999999\r\n\r\nno"};
    uint32_t taken = 0;
    for (round_no = 0; round_no < rounds; round_no++) {
        uint8_t m[600], *copy;
        memset(m, 0, sizeof m);

        uint16_t type = rnd(2) ? DNS_A : DNS_AAAA;
        net_addr_t ip;
        uint32_t ttl, len = (uint32_t)build_query(m, 7, "www.example.com", type), answers_n = rnd(4);
        m[2] = 0x81; m[3] = 0x80; m[7] = (uint8_t)answers_n;
        for (uint32_t i = 0; i < answers_n; i++) {
            uint16_t kind = rnd(3) ? type : 5, n = kind == 5 ? 6 : type == DNS_A ? 4 : 16;
            put16(m + len, 0xC00C); put16(m + len + 2, kind); put16(m + len + 4, 1); put32(m + len + 6, 300); put16(m + len + 10, n);
            len += 12u + n;
        }
        damage(m + 2, len - 2, 4);
        if (rnd(3) == 0) len = rnd(len + 1);
        copy = alone(m, len);
        taken += parse_response(copy, (int)len, 7, type, &ip, &ttl) == 1;
        free(copy);

        dhcp_reply_t reply;
        static const uint8_t options[] = {53, 1, 5, 54, 4, 10, 0, 2, 2, 51, 4, 0, 1, 0x51, 0x80, 1, 4, 255, 255, 255, 0, 3, 4, 10, 0, 2, 2, 6, 8, 10, 0, 2, 3, 8, 8, 8, 8, 0, 0, 255};
        build(m, DHCP_REQUEST, 0x12345678, 0, 0);
        m[0] = 2;
        memcpy(m + 240, options, sizeof options);
        damage(m + 240, sizeof options, 3);
        len = 240 + (rnd(2) ? sizeof options : rnd(sizeof options + 1));
        if (rnd(50) == 0) len = rnd(241);
        copy = alone(m, len);
        taken += parse(copy, (uint16_t)len, 0x12345678, &reply);
        free(copy);

        static headers_t h;
        char* place = malloc(40);
        const char* page = pages[rnd(3)];
        len = (uint32_t)strlen(page);
        memcpy(m, page, len);
        damage(m, len, 4);
        copy = alone(m, len);
        headers_init(&h, place, 40);
        h.cookie = cookie;
        body_t b = {.sink = sink, .deliver = 1};
        int body = 0;
        for (uint32_t at = 0; at < len && !h.bad && !b.done;) {
            uint32_t n = 1 + rnd(len - at);
            if (body) { body_feed(&b, copy + at, n); at += n; }
            else at += headers_feed(&h, copy + at, n);
            if (h.done && !body) { body = 1; b.chunked = h.chunked; b.remaining = h.content_length; taken++; }
        }
        MUST(b.delivered <= len && strlen(place) < 40);
        free(copy);

        char *host = malloc(HOST_MAX), *path = malloc(30);
        uint16_t port;
        int secure = 0;
        m[0] = '\0';
        len = (uint32_t)snprintf((char*)m, sizeof m, "%s%s%s%s", rnd(2) ? "https://" : "", rnd(2) ? "[2001:db8::1]" : "www.example.com", rnd(2) ? ":8443" : "", rnd(2) ? "/a/long/path/that/does/not/fit?x#y" : "/x");
        damage(m, len, 3);
        copy = alone(m, (uint32_t)strlen((char*)m) + 1);
        if (parse_url((char*)copy, &secure, host, &port, path, 30) == 0) { MUST(strlen(host) < HOST_MAX && strlen(path) < 30); taken++; }
        free(copy); free(host); free(path); free(place);
    }
    return taken;
}

int main(int argc, char** argv) {
    uint32_t rounds = argc > 1 ? (uint32_t)atoi(argv[1]) : 100000;
    CHECK(texts(rounds) > rounds / 20);
    CHECK(servers(rounds) > rounds);
    frames(rounds * 4);
    REPORT("net_damage");
}
