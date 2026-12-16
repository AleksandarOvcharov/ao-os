/* HTTP/1.1 GET: request, headers, redirects. */
#include "http_internal.h"

static char hdr[HDR_MAX];   /* header block; the stack is too small for this */

int icmp_prefix(const char* line, const char* name) {
    while (*name) {
        char a = *line++, b = *name++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != b) return 0;
    }
    return 1;
}

static void put(char* b, int* n, int max, const char* s) {
    while (*s && *n < max - 1) b[(*n)++] = *s++;
    b[*n] = '\0';
}

/* One request/response exchange. Returns status or NET_HTTP_ERR_*;
 * *location is filled (and the body suppressed) for redirects. */
static int fetch_once(const char* host, uint16_t port, const char* path,
                      net_http_sink_t sink, void* ctx, net_http_result_t* res,
                      char* location, int loc_max) {
    uint32_t ip = 0;
    if (net_dns_resolve(host, &ip) != 1) return NET_HTTP_ERR_DNS;
    res->server_ip = ip;

    int h = net_tcp_open(ip, port);
    if (h < 0) return NET_HTTP_ERR_CONNECT;

    char req[512];
    int rn = 0;
    req[0] = '\0';
    put(req, &rn, sizeof(req), "GET ");
    put(req, &rn, sizeof(req), path);
    put(req, &rn, sizeof(req), " HTTP/1.1\r\nHost: ");
    put(req, &rn, sizeof(req), host);
    if (port != 80) {
        char t[8]; uint32_t tp = 0;
        net_append_u32(t, &tp, sizeof(t), port);
        t[tp] = '\0';
        put(req, &rn, sizeof(req), ":");
        put(req, &rn, sizeof(req), t);
    }
    put(req, &rn, sizeof(req), "\r\nUser-Agent: AO-OS/1.0\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
    if (net_tcp_write(h, req, (uint32_t)rn) != rn) { net_tcp_release(h); return NET_HTTP_ERR_SEND; }

    body_t b;
    memset(&b, 0, sizeof(b));
    b.remaining = -1;
    b.sink = sink;
    b.ctx = ctx;
    b.deliver = 1;

    int hlen = 0, in_body = 0, status = 0, result = 0;
    location[0] = '\0';
    res->content_length = -1;

    uint8_t buf[1024];
    uint32_t idle_end = timer_get_ticks() + IDLE_TICKS;
    for (;;) {
        if (in_body && b.done) break;
        int n = net_tcp_read(h, buf, sizeof(buf), 50);
        if (n < 0) {
            /* Peer closed. Fine for close-delimited bodies; an error if the
             * headers never finished or a declared length wasn't reached. */
            if (!in_body) result = NET_HTTP_ERR_PROTOCOL;
            else if (!b.done && (b.chunked || b.remaining > 0)) result = NET_HTTP_ERR_TRUNCATED;
            break;
        }
        if (n == 0) {
            if (!net_time_before(timer_get_ticks(), idle_end)) { result = NET_HTTP_ERR_TIMEOUT; break; }
            continue;
        }
        idle_end = timer_get_ticks() + IDLE_TICKS;

        if (in_body) { body_feed(&b, buf, (uint32_t)n); continue; }

        int take = n;
        if (hlen + take > HDR_MAX - 1) take = HDR_MAX - 1 - hlen;
        memcpy(hdr + hlen, buf, (size_t)take);
        hlen += take;
        hdr[hlen] = '\0';

        int end = -1;
        for (int i = 3; i < hlen; i++)
            if (hdr[i - 3] == '\r' && hdr[i - 2] == '\n' && hdr[i - 1] == '\r' && hdr[i] == '\n') { end = i + 1; break; }
        if (end < 0) {
            if (hlen >= HDR_MAX - 1) { result = NET_HTTP_ERR_PROTOCOL; break; }
            continue;
        }

        /* Status line: "HTTP/1.x NNN ..." */
        const char* s = hdr;
        if (!icmp_prefix(s, "http/1.")) { result = NET_HTTP_ERR_PROTOCOL; break; }
        while (*s && *s != ' ') s++;
        while (*s == ' ') s++;
        while (*s >= '0' && *s <= '9') status = status * 10 + (*s++ - '0');
        if (status < 100) { result = NET_HTTP_ERR_PROTOCOL; break; }

        /* Header fields. */
        const char* line = hdr;
        while (line < hdr + end) {
            const char* nl = line;
            while (nl < hdr + end && *nl != '\n') nl++;
            const char* v;
            if (icmp_prefix(line, "content-length:")) {
                v = line + 15;
                while (*v == ' ') v++;
                int32_t cl = 0;
                while (*v >= '0' && *v <= '9') cl = cl * 10 + (*v++ - '0');
                res->content_length = cl;
                b.remaining = cl;
            } else if (icmp_prefix(line, "transfer-encoding:")) {
                for (const char* t = line + 18; t < nl; t++)
                    if (icmp_prefix(t, "chunked")) { b.chunked = 1; res->content_length = -1; break; }
            } else if (icmp_prefix(line, "location:")) {
                v = line + 9;
                while (*v == ' ') v++;
                int li = 0;
                while (v < nl && *v != '\r' && li < loc_max - 1) location[li++] = *v++;
                location[li] = '\0';
            }
            line = nl + 1;
        }

        int is_redirect = (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && location[0];
        if (is_redirect) b.deliver = 0;
        if (status == 204 || status == 304 || status < 200) { b.done = 1; }
        if (!b.chunked && b.remaining == 0) b.done = 1;
        in_body = 1;
        if (n > take) { /* header buffer was full; cannot happen once end was found */ }
        /* Anything after the header block in what we've buffered is body. */
        if (hlen > end) body_feed(&b, (const uint8_t*)hdr + end, (uint32_t)(hlen - end));
    }

    net_tcp_release(h);
    res->body_bytes = b.delivered;
    if (result != 0) return result;
    return status;
}

int net_http_get(const char* url, net_http_sink_t sink, void* ctx, net_http_result_t* res) {
    net_http_result_t local;
    if (!res) res = &local;
    memset(res, 0, sizeof(*res));
    res->content_length = -1;
    if (!url || !*url) return NET_HTTP_ERR_URL;

    char host[HOST_MAX], path[PATH_MAX_], loc[PATH_MAX_ + HOST_MAX];
    uint16_t port;
    int r = parse_url(url, host, &port, path);
    if (r < 0) return r;

    for (int hop = 0; hop <= MAX_REDIRS; hop++) {
        /* Record where we are, for the caller. */
        uint32_t p = 0;
        res->final_url[0] = '\0';
        net_append_str(res->final_url, &p, sizeof(res->final_url), "http://");
        net_append_str(res->final_url, &p, sizeof(res->final_url), host);
        if (port != 80) {
            net_append_str(res->final_url, &p, sizeof(res->final_url), ":");
            net_append_u32(res->final_url, &p, sizeof(res->final_url), port);
        }
        net_append_str(res->final_url, &p, sizeof(res->final_url), path);
        res->final_url[p < sizeof(res->final_url) ? p : sizeof(res->final_url) - 1] = '\0';

        int status = fetch_once(host, port, path, sink, ctx, res, loc, sizeof(loc));
        if (status < 0) return status;
        res->status = status;

        int redirect = (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && loc[0];
        if (!redirect) return status;

        if (icmp_prefix(loc, "https://")) {
            /* Report the target so the user can see where it wanted to go. */
            uint32_t q = 0;
            res->final_url[0] = '\0';
            net_append_str(res->final_url, &q, sizeof(res->final_url), loc);
            res->final_url[q < sizeof(res->final_url) ? q : sizeof(res->final_url) - 1] = '\0';
            return NET_HTTP_ERR_HTTPS;
        }
        if (loc[0] == '/') {
            strncpy(path, loc, PATH_MAX_ - 1);
            path[PATH_MAX_ - 1] = '\0';
        } else {
            r = parse_url(loc, host, &port, path);
            if (r < 0) return r;
        }
    }
    return NET_HTTP_ERR_REDIRECTS;
}
