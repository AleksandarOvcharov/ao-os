/* One line of the settings as text, and all of them back. */
#include "config_internal.h"

/* An address that one computer can have. */
static int for_one(net_addr_t a) {
    uint32_t ip = net_to_v4(a);
    if (net_is_v4(a)) return ip >> 24 != 0 && ip >> 24 != 127 && ip >> 24 < 224;
    return a.b[0] != 0xFF && a.b[0] != 0;           /* no group, and not :: or ::1 */
}

static const char* parse_ip(const char* line, char word[NET_WORD], net_settings_t* s) {
    char* slash = word;
    while (*slash && *slash != '/') slash++;
    int bits = *slash ? net_number(slash + 1, slash + strlen(slash), 30) : -1;
    net_addr_t a;
    *slash = '\0';
    if (bits < 1 || !net_parse_addr(word, &a) || !net_is_v4(a) || !for_one(a)) return "after ip comes dhcp, or an address like 192.168.1.5/24";
    uint32_t ip = net_to_v4(a), mask = 0xFFFFFFFFu << (32 - bits), gateway = 0;
    if (!(ip & ~mask) || (ip | mask) == 0xFFFFFFFFu) return "that address is the network's own, or everyone's";

    net_word(&line, word);
    if (*word) {
        if (!net_parse_addr(word, &a) || !(gateway = net_to_v4(a))) return "that gateway is no address like 192.168.1.1";
        if ((gateway & mask) != (ip & mask) || gateway == ip || !(gateway & ~mask) || (gateway | mask) == 0xFFFFFFFFu)
            return "the gateway must be another computer in the same network";
    }
    net_word(&line, word);
    if (*word) return "after the gateway comes nothing";
    s->ip = ip;
    s->mask = mask;
    s->gateway = gateway;
    return 0;
}

const char* settings_parse(const char* line, net_settings_t* s) {
    char what[NET_WORD], word[NET_WORD], more[NET_WORD];
    net_word(&line, what);
    net_word(&line, word);
    const char* rest = line;
    net_word(&rest, more);

    if (strcmp(what, "ip") == 0 && strcmp(word, "dhcp") != 0) return parse_ip(line, word, s);
    if (strcmp(what, "ip") != 0 && strcmp(what, "dns") != 0 && strcmp(what, "ip6") != 0) return "it knows ip, dns and ip6";
    if (*more) return "there is a word too many";
    if (strcmp(what, "ip") == 0) {
        s->ip = s->mask = s->gateway = 0;
    } else if (strcmp(what, "dns") == 0) {
        net_addr_t a = {{0}};
        if (strcmp(word, "auto") != 0 && (!net_parse_addr(word, &a) || !for_one(a))) return "after dns comes auto, or an address like 192.168.1.1";
        s->dns = a;
    } else {
        if (strcmp(word, "auto") != 0 && strcmp(word, "off") != 0) return "after ip6 comes auto or off";
        s->no_ip6 = strcmp(word, "off") == 0;
    }
    return 0;
}

void settings_print(const net_settings_t* s, char* out, uint32_t max) {
    uint32_t n = 0;
    net_append_str(out, &n, max, "ip ");
    if (s->ip) {
        uint32_t bits = 0;
        while (bits < 32 && s->mask << bits) bits++;
        net_append_addr(out, &n, max, net_v4(s->ip));
        net_append_str(out, &n, max, "/");
        net_append_u32(out, &n, max, bits);
        if (s->gateway) {
            net_append_str(out, &n, max, " ");
            net_append_addr(out, &n, max, net_v4(s->gateway));
        }
    } else net_append_str(out, &n, max, "dhcp");
    net_append_str(out, &n, max, "\ndns ");
    if (net_addr_none(s->dns)) net_append_str(out, &n, max, "auto");
    else net_append_addr(out, &n, max, s->dns);
    net_append_str(out, &n, max, s->no_ip6 ? "\nip6 off\n" : "\nip6 auto\n");
    out[n < max ? n : max - 1] = '\0';
}
