/* HTTP/1.1 GET over TCP or TLS: request, headers, redirects. */
#include "http_internal.h"

static headers_t headers;   /* the stack is too small for this */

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
static int fetch_once(int secure, const char* host, uint16_t port, const char* path,
                      net_http_sink_t sink, void* ctx, net_http_result_t* res,
                      char* location, int loc_max) {
    uint32_t ip = 0;
    if (net_dns_resolve(host, &ip) != 1) return NET_HTTP_ERR_DNS;
    res->server_ip = ip;

    stream_t stream;
    int opened = stream_open(&stream, secure, host, ip, port);
    if (opened != 0) return opened;

    char req[512];
    int rn = 0;
    req[0] = '\0';
    put(req, &rn, sizeof(req), "GET ");
    put(req, &rn, sizeof(req), path);
    put(req, &rn, sizeof(req), " HTTP/1.1\r\nHost: ");
    put(req, &rn, sizeof(req), host);
    if (port != (secure ? 443 : 80)) {
        char t[8]; uint32_t tp = 0;
        net_append_u32(t, &tp, sizeof(t), port);
        t[tp] = '\0';
        put(req, &rn, sizeof(req), ":");
        put(req, &rn, sizeof(req), t);
    }
    put(req, &rn, sizeof(req), "\r\nUser-Agent: AO-OS/1.0\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
    if (stream_write(&stream, req, (uint32_t)rn) != 0) { stream_close(&stream); return NET_HTTP_ERR_SEND; }

    body_t b;
    memset(&b, 0, sizeof(b));
    b.remaining = -1;
    b.sink = sink;
    b.ctx = ctx;
    b.deliver = 1;

    int in_body = 0, result = 0;
    headers_init(&headers, location, loc_max);
    res->content_length = -1;

    uint8_t buf[1024];
    uint32_t idle_end = timer_get_ticks() + IDLE_TICKS;
    for (;;) {
        if (in_body && b.done) break;
        int n = stream_read(&stream, buf, sizeof(buf), 50);
        if (n < 0) {
            /* Peer closed. Fine for close-delimited bodies; an error if the
             * headers never finished or a declared length wasn't reached. */
            if (!in_body) result = NET_HTTP_ERR_PROTOCOL;
            else if (!b.done && (b.chunked || b.remaining > 0 || n == -2)) result = NET_HTTP_ERR_TRUNCATED;
            break;
        }
        if (n == 0) {
            if (!net_time_before(timer_get_ticks(), idle_end)) { result = NET_HTTP_ERR_TIMEOUT; break; }
            continue;
        }
        idle_end = timer_get_ticks() + IDLE_TICKS;

        if (in_body) { body_feed(&b, buf, (uint32_t)n); continue; }

        uint32_t used = headers_feed(&headers, buf, (uint32_t)n);
        if (headers.bad) { result = NET_HTTP_ERR_PROTOCOL; break; }
        if (!headers.done) continue;

        int status = headers.status;
        res->content_length = headers.chunked ? -1 : headers.content_length;
        b.chunked = headers.chunked;
        b.remaining = headers.content_length;
        int is_redirect = (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && location[0];
        if (is_redirect) {
            if (headers.location_too_long) { result = NET_HTTP_ERR_URL; break; }
            b.deliver = 0;
        }
        if (status == 204 || status == 304 || status < 200) b.done = 1;
        if (!b.chunked && b.remaining == 0) b.done = 1;
        in_body = 1;
        if (used < (uint32_t)n) body_feed(&b, buf + used, (uint32_t)n - used);
    }

    stream_close(&stream);
    res->body_bytes = b.delivered;
    if (result != 0) return result;
    return headers.status;
}

int net_http_get(const char* url, net_http_sink_t sink, void* ctx, net_http_result_t* res) {
    net_http_result_t local;
    if (!res) res = &local;
    memset(res, 0, sizeof(*res));
    res->content_length = -1;
    if (!url || !*url) return NET_HTTP_ERR_URL;

    char host[HOST_MAX], path[PATH_MAX_], loc[PATH_MAX_ + HOST_MAX];
    uint16_t port;
    int secure = 0;
    int r = parse_url(url, &secure, host, &port, path);
    if (r < 0) return r;

    for (int hop = 0; hop <= MAX_REDIRS; hop++) {
        /* Record where we are, for the caller. */
        uint32_t p = 0;
        res->final_url[0] = '\0';
        net_append_str(res->final_url, &p, sizeof(res->final_url), secure ? "https://" : "http://");
        net_append_str(res->final_url, &p, sizeof(res->final_url), host);
        if (port != (secure ? 443 : 80)) {
            net_append_str(res->final_url, &p, sizeof(res->final_url), ":");
            net_append_u32(res->final_url, &p, sizeof(res->final_url), port);
        }
        net_append_str(res->final_url, &p, sizeof(res->final_url), path);
        res->final_url[p < sizeof(res->final_url) ? p : sizeof(res->final_url) - 1] = '\0';

        int status = fetch_once(secure, host, port, path, sink, ctx, res, loc, sizeof(loc));
        if (status < 0) return status;
        res->status = status;

        int redirect = (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && loc[0];
        if (!redirect) return status;

        if (loc[0] == '/' && loc[1] != '/') {
            strncpy(path, loc, PATH_MAX_ - 1);
            path[PATH_MAX_ - 1] = '\0';
        } else {
            /* "//host/path" keeps the scheme we are on. */
            r = parse_url(loc[0] == '/' ? loc + 2 : loc, &secure, host, &port, path);
            if (r < 0) return r;
        }
    }
    return NET_HTTP_ERR_REDIRECTS;
}
