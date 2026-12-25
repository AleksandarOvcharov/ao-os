/* A rule as a line of text, and back. */
#include "firewall_internal.h"

/* The next word of *s; empty at the end, and also if it is too long to be one that we know. */
static void take_word(const char** s, char out[48]) {
    int n = 0;
    while (**s == ' ' || **s == '\t') (*s)++;
    for (; **s && **s != ' ' && **s != '\t'; (*s)++) if (n < 47) out[n++] = **s;
    out[n] = '\0';
}

/* Digits up to `end`. -1 = it is no number, or more than most. */
static int number(const char* s, const char* end, int most) {
    int v = 0;
    if (s == end) return -1;
    for (; s < end; s++) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + *s - '0';
        if (v > most) return -1;
    }
    return v;
}

static const char* find(const char* s, char c) {
    while (*s && *s != c) s++;
    return s;
}

static int parse_ports(const char* s, fw_rule_t* r) {
    const char *end = s + strlen(s), *dash = find(s, '-');
    int first = number(s, dash, 65535), last = *dash ? number(dash + 1, end, 65535) : first;
    if (first < 1 || last < first) return 0;
    r->first = (uint16_t)first;
    r->last = (uint16_t)last;
    return 1;
}

static int parse_net(char* s, fw_rule_t* r) {
    char* slash = s + (find(s, '/') - s);
    int bits = *slash ? number(slash + 1, s + strlen(s), 128) : 128, cut = *slash != 0;
    *slash = '\0';
    if (bits < 0 || !net_parse_addr(s, &r->addr)) return 0;
    if (net_is_v4(r->addr) && cut) {
        if (bits > 32) return 0;
        bits += 96;
    }
    r->bits = bits;
    return 1;
}

const char* fw_parse(const char* text, fw_rule_t* out) {
    fw_rule_t r = { .bits = -1 };
    char word[48];

    take_word(&text, word);
    r.deny = strcmp(word, "deny") == 0;
    if (!r.deny && strcmp(word, "allow") != 0) return "it begins with allow or deny";
    take_word(&text, word);
    r.out = strcmp(word, "out") == 0;
    if (!r.out && strcmp(word, "in") != 0) return "after that comes in or out";

    for (take_word(&text, word); *word; take_word(&text, word)) {
        int what = strcmp(word, "tcp") == 0 ? FW_TCP : strcmp(word, "udp") == 0 ? FW_UDP : strcmp(word, "ping") == 0 ? FW_PING : 0;
        if (what) {
            if (r.what) return "only one of tcp, udp and ping";
            r.what = (uint8_t)what;
        } else if (strcmp(word, "port") == 0) {
            take_word(&text, word);
            if (r.first || !parse_ports(word, &r)) return "a port is a number from 1 to 65535, or two with - between them";
        } else if (strcmp(word, r.out ? "to" : "from") == 0) {
            take_word(&text, word);
            if (r.bits >= 0 || !parse_net(word, &r)) return "that is no address, like 10.0.2.2, 10.0.2.0/24 or fe80::/10";
        } else {
            return r.out ? "it knows tcp, udp, ping, port and to" : "it knows tcp, udp, ping, port and from";
        }
    }
    if (r.what == FW_PING && r.first) return "a ping has no port";
    if (!r.what) r.what = r.first ? FW_TCP | FW_UDP : FW_TCP | FW_UDP | FW_PING;
    *out = r;
    return 0;
}

void fw_print(const fw_rule_t* r, char out[FIREWALL_LINE]) {
    uint32_t n = 0, max = FIREWALL_LINE;
    net_append_str(out, &n, max, r->deny ? "deny" : "allow");
    net_append_str(out, &n, max, r->out ? " out" : " in");
    if (r->what == FW_TCP) net_append_str(out, &n, max, " tcp");
    if (r->what == FW_UDP) net_append_str(out, &n, max, " udp");
    if (r->what == FW_PING) net_append_str(out, &n, max, " ping");
    if (r->first) {
        net_append_str(out, &n, max, " port ");
        net_append_u32(out, &n, max, r->first);
        if (r->last != r->first) {
            net_append_str(out, &n, max, "-");
            net_append_u32(out, &n, max, r->last);
        }
    }
    if (r->bits >= 0) {
        net_append_str(out, &n, max, r->out ? " to " : " from ");
        net_append_addr(out, &n, max, r->addr);
        if (r->bits < 128) {
            net_append_str(out, &n, max, "/");
            net_append_u32(out, &n, max, (uint32_t)(net_is_v4(r->addr) ? r->bits - 96 : r->bits));
        }
    }
    out[n < max ? n : max - 1] = '\0';
}
