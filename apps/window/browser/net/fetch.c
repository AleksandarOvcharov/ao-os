#include "net.h"
#include "string.h"
#include "http_parse.h"

#define REDIRECTS 6
#define COOKIE_MAX 8192                 /* what one request may carry */

static char* out;
static int out_size;

static void sink(void* ctx, const uint8_t* data, uint32_t n) {
    (void)ctx;
    if (n > (uint32_t)(RAW_MAX - out_size)) n = (uint32_t)(RAW_MAX - out_size);
    memcpy(out + out_size, data, n);
    out_size += (int)n;
}

static char* add(char* to, const char* s) { while (*s) *to++ = *s++; *to = '\0'; return to; }

static int is_redirect(int status) { return status == 301 || status == 302 || status == 303 || status == 307 || status == 308; }

static const char* asked;               /* the address that is answering */
static int seconds(void) { return ao_uptime() / 100; }
static void keep_cookie(const char* line) { cookies_set(asked, line, seconds()); }

/* One question and its answer. 0, or -1 with *why. */
static int ask(const char* url, const char* from, const char* data, char* location, reply_t* reply, int (*progress)(int), const char** why) {
    static char host[HOST_MAX], path[URL_MAX], request[2 * URL_MAX + COOKIE_MAX + 512], reason[128];
    static headers_t h;
    static uint8_t buf[16384];
    uint16_t port;
    int secure = 0, sock;
    ao_addr_t ip[2];
    if (parse_url(url, &secure, host, &port, path, sizeof path) != 0) { *why = "This is not a web address."; return -1; }
    if (secure) {
        sock = ao_tls_connect(host, port);
        if (sock < 0) {
            char* p = add(reason, "There is no secure connection: ");
            ao_tls_error(p, (uint32_t)(reason + sizeof reason - p));
            *why = ao_lookup(host, ip) < 0 ? "This site was not found." : reason;
            return -1;
        }
    } else {
        if (ao_lookup(host, ip) < 0) { *why = "This site was not found."; return -1; }
        sock = ao_connect_host(host, port);
        if (sock < 0) { *why = "The server does not answer."; return -1; }
    }

    char number[12], *p = add(add(add(add(request, data ? "POST " : "GET "), path), " HTTP/1.1\r\nHost: "), host);
    if (port != (secure ? 443 : 80)) { ao_itoa(port, number); p = add(add(p, ":"), number); }
    if (data) {
        ao_itoa((int)ao_strlen(data), number);
        p = add(add(p, "\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: "), number);
        if (from[0]) {                                  /* servers check it: a form of another site is not theirs */
            p = add(p, "\r\nOrigin: ");
            int slashes = 0;
            for (const char* f = from; *f && (slashes += *f == '/') < 3; f++) *p++ = *f;
        }
    }
    char* cookies = add(p, "\r\nCookie: ");
    int size = cookies_for(url, from, data != 0, seconds(), cookies, COOKIE_MAX);
    if (size) p = cookies + size;
    p = add(p, "\r\nUser-Agent: AO-OS/1.0\r\nAccept: text/html, text/plain, */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n");
    int length = (int)(p - request), n = ao_send(sock, request, (uint32_t)length), result = -1;

    body_t body = { .remaining = -1, .sink = sink, .deliver = 1 };
    headers_init(&h, location, URL_MAX);
    h.cookie = keep_cookie;
    asked = url;
    out_size = 0;
    *why = "The connection was cut off.";
    if (n == length && data && *data && ao_send(sock, data, (uint32_t)ao_strlen(data)) != (int)ao_strlen(data)) n = -1;
    if (n == length) for (;;) {
        if (progress(out_size)) { *why = "Stopped."; break; }
        n = ao_recv(sock, buf, sizeof buf);
        if (n == AO_NET_TIMEOUT) *why = "The server has stopped answering.";
        if (n <= 0) {                                   /* what came so far can still be read */
            if (h.done) { reply->whole = n == 0 && !body.chunked && body.remaining <= 0; result = 0; }
            break;
        }
        uint32_t used = 0;
        if (!h.done) {
            used = headers_feed(&h, buf, (uint32_t)n);
            if (h.bad) { *why = "The server's answer is not a web page."; break; }
            if (!h.done) continue;
            body.chunked = h.chunked;
            body.remaining = h.content_length;
            if (h.status == 204 || h.status == 304 || (!h.chunked && !h.content_length) || (is_redirect(h.status) && location[0])) body.done = 1;
        }
        if (!body.done) body_feed(&body, buf + used, (uint32_t)n - used);
        if (body.done || out_size == RAW_MAX) { reply->whole = body.done; result = 0; break; }
    }
    ao_sockclose(sock);
    reply->status = h.status;
    ao_strcpy(reply->type, h.type);
    if (h.location_too_long) location[0] = '\0';
    return result;
}

int fetch(char* url, const char* from, const char** data, char* raw, reply_t* reply, int (*progress)(int), const char** why) {
    static char location[URL_MAX], next[URL_MAX];
    out = raw;
    for (int i = 0; i < REDIRECTS; i++) {
        if (ask(url, from, *data, location, reply, progress, why) != 0) return -1;
        if (!is_redirect(reply->status) || !location[0]) return out_size;
        if (url_join(url, location, next) != 0) { *why = "The server sends us to an address that cannot be opened."; return -1; }
        if (reply->status != 307 && reply->status != 308) *data = 0;
        if (*data && icmp_prefix(url, "https:") && !icmp_prefix(next, "https:")) { *why = "The server wants the form sent on without encryption."; return -1; }
        ao_strcpy(url, next);
    }
    *why = "The server sends us from one address to another without end.";
    return -1;
}
