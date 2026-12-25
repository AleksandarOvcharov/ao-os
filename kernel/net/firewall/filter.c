/* Asking the rules. */
#include "firewall_internal.h"

/* shortcut: who sends datagrams to more than this many places in a minute, under a rule that denies the answers, misses
 * the oldest of them; make it larger when a program needs that. */
#define TALKS      32
#define TALK_TICKS 6000

fw_rules_t fw_rules;

/* Datagrams have no connection: whoever got one from us may answer for a minute. */
static struct {
    net_addr_t to;
    uint16_t port, their_port;
    uint32_t when;
    int used;
} talks[TALKS];

static int same_net(net_addr_t a, net_addr_t b, int bits) {
    if (net_is_v4(a) != net_is_v4(b)) return 0;
    int i = 0;
    for (; bits >= 8; bits -= 8, i++) if (a.b[i] != b.b[i]) return 0;
    return !bits || !((a.b[i] ^ b.b[i]) >> (8 - bits));
}

static int allowed(int out, int what, net_addr_t other, uint16_t port) {
    if (fw_rules.broken && !out) return 0;
    for (int i = 0; i < fw_rules.n; i++) {
        fw_rule_t* r = &fw_rules.rule[i];
        if (r->out != out || !(r->what & what) || (r->first && (port < r->first || port > r->last))) continue;
        if (r->bits >= 0 && !same_net(r->addr, other, r->bits)) continue;
        r->used++;
        return !r->deny;
    }
    fw_rules.none_used++;
    return 1;
}

static int ask(int out, int what, net_addr_t other, uint16_t port) {
    uint64_t fl = net_irq_save();
    int r = allowed(out, what, other, port);
    net_irq_restore(fl);
    return r;
}

int fw_in(int what, net_addr_t from, uint16_t port) { return ask(0, what, from, port); }
int fw_out(int what, net_addr_t to, uint16_t port) { return ask(1, what, to, port); }

int fw_out_udp(uint16_t port, net_addr_t to, uint16_t their_port) {
    if (port == FW_DHCP_PORT) return 1;
    uint64_t fl = net_irq_save();
    int r = allowed(1, FW_UDP, to, their_port), at = 0;
    uint32_t now = timer_get_ticks();
    for (int i = 0; r && i < TALKS; i++) {
        if (talks[i].used && talks[i].port == port && talks[i].their_port == their_port && net_addr_eq(talks[i].to, to)) { at = i; break; }
        if (!talks[at].used) continue;
        if (!talks[i].used || now - talks[i].when > now - talks[at].when) at = i;
    }
    if (r) {
        talks[at].to = to;
        talks[at].port = port;
        talks[at].their_port = their_port;
        talks[at].when = now;
        talks[at].used = 1;
    }
    net_irq_restore(fl);
    return r;
}

int fw_in_udp(uint16_t port, net_addr_t from, uint16_t their_port) {
    if (port == FW_DHCP_PORT) return 1;
    uint32_t now = timer_get_ticks();
    for (int i = 0; i < TALKS; i++)
        if (talks[i].used && talks[i].port == port && talks[i].their_port == their_port && now - talks[i].when < TALK_TICKS &&
            net_addr_eq(talks[i].to, from)) return 1;
    return fw_in(FW_UDP, from, port);
}
