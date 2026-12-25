/* URL parsing. */
#include "http_parse.h"

int parse_url(const char* url, int* secure, char* host, uint16_t* port, char* path, int path_max) {
    if (icmp_prefix(url, "https://")) { url += 8; *secure = 1; }
    else if (icmp_prefix(url, "http://")) { url += 7; *secure = 0; }
    for (const char* p = url; *p; p++) if ((unsigned char)*p <= 0x20) return -1;

    int hl = 0;
    int literal = *url == '[';              /* [fe80::1]: its colons are no port */
    while (*url && *url != '/' && (literal || *url != ':')) {
        if (hl >= HOST_MAX - 1) return -1;
        if (*url == ']') literal = 0;
        host[hl++] = *url++;
    }
    host[hl] = '\0';
    if (hl == 0 || literal) return -1;

    *port = *secure ? 443 : 80;
    if (*url == ':') {
        url++;
        uint32_t pv = 0;
        int digits = 0;
        while (*url >= '0' && *url <= '9') { pv = pv * 10 + (uint32_t)(*url++ - '0'); digits++; if (pv > 65535) return -1; }
        if (!digits || pv == 0) return -1;
        *port = (uint16_t)pv;
    }
    if (*url && *url != '/') return -1;
    int pl = 0;
    if (!*url) path[pl++] = '/';
    while (*url) {
        if (pl >= path_max - 1) return -1;
        path[pl++] = *url++;
    }
    path[pl] = '\0';
    return 0;
}
