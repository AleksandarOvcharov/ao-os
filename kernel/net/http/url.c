/* URL parsing. */
#include "http_internal.h"

int parse_url(const char* url, int* secure, char* host, uint16_t* port, char* path) {
    if (icmp_prefix(url, "https://")) { url += 8; *secure = 1; }
    else if (icmp_prefix(url, "http://")) { url += 7; *secure = 0; }
    for (const char* p = url; *p; p++) if ((unsigned char)*p <= 0x20) return NET_HTTP_ERR_URL;

    int hl = 0;
    while (*url && *url != '/' && *url != ':') {
        if (hl >= HOST_MAX - 1) return NET_HTTP_ERR_URL;
        host[hl++] = *url++;
    }
    host[hl] = '\0';
    if (hl == 0) return NET_HTTP_ERR_URL;

    *port = *secure ? 443 : 80;
    if (*url == ':') {
        url++;
        uint32_t pv = 0;
        int digits = 0;
        while (*url >= '0' && *url <= '9') { pv = pv * 10 + (uint32_t)(*url++ - '0'); digits++; if (pv > 65535) return NET_HTTP_ERR_URL; }
        if (!digits || pv == 0) return NET_HTTP_ERR_URL;
        *port = (uint16_t)pv;
    }
    if (*url && *url != '/') return NET_HTTP_ERR_URL;
    int pl = 0;
    if (!*url) path[pl++] = '/';
    while (*url) {
        if (pl >= PATH_MAX_ - 1) return NET_HTTP_ERR_URL;
        path[pl++] = *url++;
    }
    path[pl] = '\0';
    return 0;
}
