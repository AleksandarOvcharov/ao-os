/* Minimal HTTP/1.1 GET client: DNS, TCP, header parsing, Content-Length and
 * chunked bodies, redirects (plain http only - AO OS has no TLS). */
#include "net_internal.h"
#include "string.h"

#define HDR_MAX    2048
#define HOST_MAX   96
#define PATH_MAX_  160
#define MAX_REDIRS 4
#define IDLE_TICKS 1000   /* give up after 10 s without data */

enum { CS_SIZE, CS_DATA, CS_CRLF, CS_DONE };

typedef struct {
    int chunked;
    int32_t remaining;        /* identity body: bytes left, -1 = until close */
    int cs;                   /* chunk state */
    uint32_t chunk_left;
    uint32_t size_acc;
    int have_digit, in_ext;
    int done;
    int deliver;
    net_http_sink_t sink;
    void* ctx;
    uint32_t delivered;
} body_t;

static char hdr[HDR_MAX];   /* header block; the stack is too small for this */

static int icmp_prefix(const char* line, const char* name) {
    while (*name) {
        char a = *line++, b = *name++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (a != b) return 0;
    }
    return 1;
}

static void emit(body_t* b, const uint8_t* d, uint32_t n) {
    if (!n) return;
    b->delivered += n;
    if (b->deliver && b->sink) b->sink(b->ctx, d, n);
}

static void body_feed(body_t* b, const uint8_t* d, uint32_t n) {
    if (!b->chunked) {
        if (b->remaining >= 0) {
            if ((int32_t)n > b->remaining) n = (uint32_t)b->remaining;
            b->remaining -= (int32_t)n;
            if (b->remaining == 0) b->done = 1;
        }
        emit(b, d, n);
        return;
    }
    uint32_t i = 0;
    while (i < n && b->cs != CS_DONE) {
        switch (b->cs) {
        case CS_SIZE: {
            uint8_t c = d[i++];
            if (c == '\n') {
                if (b->have_digit && b->size_acc == 0) { b->cs = CS_DONE; b->done = 1; }
                else if (b->have_digit) { b->chunk_left = b->size_acc; b->cs = CS_DATA; }
                b->size_acc = 0; b->have_digit = 0; b->in_ext = 0;
            } else if (c == ';') b->in_ext = 1;
            else if (!b->in_ext) {
                int v = (c >= '0' && c <= '9') ? c - '0' :
                        (c >= 'a' && c <= 'f') ? c - 'a' + 10 :
                        (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
                if (v >= 0) { b->size_acc = (b->size_acc << 4) | (uint32_t)v; b->have_digit = 1; }
            }
            break;
        }
        case CS_DATA: {
            uint32_t take = n - i < b->chunk_left ? n - i : b->chunk_left;
            emit(b, d + i, take);
            i += take;
            b->chunk_left -= take;
            if (b->chunk_left == 0) b->cs = CS_CRLF;
            break;
        }
        case CS_CRLF:
            if (d[i++] == '\n') b->cs = CS_SIZE;
            break;
        default: i = n; break;
        }
    }
}

static int parse_url(const char* url, char* host, uint16_t* port, char* path) {
    if (icmp_prefix(url, "https://")) return NET_HTTP_ERR_HTTPS;
    if (icmp_prefix(url, "http://")) url += 7;
    for (const char* p = url; *p; p++) if ((unsigned char)*p <= 0x20) return NET_HTTP_ERR_URL;

    int hl = 0;
    while (*url && *url != '/' && *url != ':') {
        if (hl >= HOST_MAX - 1) return NET_HTTP_ERR_URL;
        host[hl++] = *url++;
    }
    host[hl] = '\0';
    if (hl == 0) return NET_HTTP_ERR_URL;

    *port = 80;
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
