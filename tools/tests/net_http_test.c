/* Host unit tests: HTTP client against a fake TCP layer serving canned replies. */
#define NET_HOST_TEST 1
#include "net_host_test.h"
#include "../../kernel/net/http/body.c"
#include "../../kernel/net/http/url.c"
#include "../../kernel/net/http/get.c"

net_status_t net_status;
net_config_t net_cfg;
uint32_t timer_get_ticks(void) { static uint32_t t; return t += 7; }
int net_dns_resolve(const char* n, uint32_t* ip) { if (!strcmp(n, "nohost")) return 0; *ip = 0x01020304; return 1; }

/* ── Fake server: one scripted response per connection ───────────────── */
#define MAX_RESP 8
static const char* responses[MAX_RESP];
static int resp_count, conn_no, piece = 7;
static const char* cur; static uint32_t cur_pos, cur_len;
static char last_request[1024];
static int opens;

static void script(int n, ...) {
    resp_count = n; conn_no = 0; opens = 0;
    const char** p = (const char**)&n; (void)p;
}
static void set(int i, const char* r) { responses[i] = r; }

int net_tcp_open(uint32_t ip, uint16_t port) {
    (void)ip; (void)port; opens++;
    if (conn_no >= resp_count) return NET_TCP_ERR_REFUSED;
    cur = responses[conn_no++]; cur_pos = 0; cur_len = (uint32_t)strlen(cur);
    return 0;
}
int net_tcp_write(int h, const void* d, uint32_t l) {
    (void)h; uint32_t n = l < sizeof(last_request) - 1 ? l : sizeof(last_request) - 1;
    memcpy(last_request, d, n); last_request[n] = 0; return (int)l;
}
int net_tcp_read(int h, void* buf, uint32_t max, uint32_t t) {
    (void)h; (void)t;
    if (cur_pos >= cur_len) return -1;
    uint32_t n = cur_len - cur_pos;
    if (n > (uint32_t)piece) n = (uint32_t)piece;     /* tiny pieces: splits headers/chunks everywhere */
    if (n > max) n = max;
    memcpy(buf, cur + cur_pos, n); cur_pos += n; return (int)n;
}
void net_tcp_release(int h) { (void)h; }

/* ── Sink ────────────────────────────────────────────────────────────── */
static char body[4096]; static uint32_t body_len;
static void sink(void* c, const uint8_t* d, uint32_t n) { (void)c; memcpy(body + body_len, d, n); body_len += n; body[body_len] = 0; }
static int get(const char* url, net_http_result_t* r) { body_len = 0; body[0] = 0; return net_http_get(url, sink, 0, r); }

int main(void) {
    net_http_result_t r;
    (void)script;

    /* Content-Length body, delivered a few bytes at a time. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 11\r\n\r\nhello world");
    CHECK(get("http://example.com/x.txt", &r) == 200);
    CHECK(strcmp(body, "hello world") == 0 && r.body_bytes == 11 && r.content_length == 11);
    CHECK(t_strstr(last_request, "GET /x.txt HTTP/1.1\r\n") == last_request);
    CHECK(t_strstr(last_request, "Host: example.com\r\n") != 0);
    CHECK(t_strstr(last_request, "Connection: close") != 0);

    /* Chunked, with a chunk extension, uppercase hex and a trailer. */
    resp_count = 1; conn_no = 0;
    set(0, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;ext=1\r\nhello\r\nA\r\n, world!!!\r\n0\r\nX-Trailer: 1\r\n\r\n");
    CHECK(get("example.com", &r) == 200);
    CHECK(strcmp(body, "hello, world!!!") == 0 && r.content_length == -1);
    CHECK(t_strstr(last_request, "GET / HTTP/1.1") == last_request);   /* bare host => "/" */

    /* No length: body runs until the peer closes. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.0 200 OK\r\n\r\nuntil close");
    CHECK(get("http://h/", &r) == 200 && strcmp(body, "until close") == 0);

    /* Truncated: declared 10, got 5, then close. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nabcde");
    CHECK(get("http://h/", &r) == NET_HTTP_ERR_TRUNCATED);
    CHECK(strcmp(body, "abcde") == 0);

    /* Truncated chunked body. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhel");
    CHECK(get("http://h/", &r) == NET_HTTP_ERR_TRUNCATED);

    /* Connection closes before headers complete. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 200 OK\r\nContent-Le");
    CHECK(get("http://h/", &r) == NET_HTTP_ERR_PROTOCOL);

    /* Garbage instead of HTTP. */
    resp_count = 1; conn_no = 0; set(0, "SSH-2.0-OpenSSH\r\n\r\n");
    CHECK(get("http://h/", &r) == NET_HTTP_ERR_PROTOCOL);

    /* Redirect chain: relative, then absolute to another host; body of the 301 suppressed. */
    resp_count = 3; conn_no = 0;
    set(0, "HTTP/1.1 301 Moved\r\nLocation: /next\r\nContent-Length: 4\r\n\r\nGONE");
    set(1, "HTTP/1.1 302 Found\r\nLocation: http://other.org:8080/final?q=1\r\nContent-Length: 0\r\n\r\n");
    set(2, "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok");
    CHECK(get("http://a.com/start", &r) == 200);
    CHECK(strcmp(body, "ok") == 0);
    CHECK(strcmp(r.final_url, "http://other.org:8080/final?q=1") == 0);
    CHECK(t_strstr(last_request, "Host: other.org:8080") != 0);

    /* Redirect to HTTPS is reported, not followed. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 301 Moved\r\nLocation: https://secure.example/\r\nContent-Length: 0\r\n\r\n");
    CHECK(get("http://a.com/", &r) == NET_HTTP_ERR_HTTPS);
    CHECK(strcmp(r.final_url, "https://secure.example/") == 0);

    /* Redirect loop gives up. */
    resp_count = 8; conn_no = 0;
    for (int i = 0; i < 8; i++) set(i, "HTTP/1.1 302 Found\r\nLocation: /loop\r\nContent-Length: 0\r\n\r\n");
    CHECK(get("http://a.com/", &r) == NET_HTTP_ERR_REDIRECTS);

    /* No body for 204 / 304 even though the connection stays "open". */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 204 No Content\r\n\r\n");
    CHECK(get("http://a.com/", &r) == 204 && body_len == 0);

    /* Error statuses are still returned with their body. */
    resp_count = 1; conn_no = 0; set(0, "HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\n\r\nnope");
    CHECK(get("http://a.com/missing", &r) == 404 && strcmp(body, "nope") == 0);

    /* URL validation. */
    CHECK(get("https://a.com/", &r) == NET_HTTP_ERR_HTTPS);
    CHECK(get("http://a.com:99999/", &r) == NET_HTTP_ERR_URL);
    CHECK(get("http://a.com:/", &r) == NET_HTTP_ERR_URL);
    CHECK(get("http://a.com/a b", &r) == NET_HTTP_ERR_URL);
    CHECK(get("http:///x", &r) == NET_HTTP_ERR_URL);
    CHECK(get("", &r) == NET_HTTP_ERR_URL);
    CHECK(get("http://nohost/", &r) == NET_HTTP_ERR_DNS);
    resp_count = 0; conn_no = 0;
    CHECK(get("http://a.com/", &r) == NET_HTTP_ERR_CONNECT);

    /* Over-long host / path are rejected rather than overflowing. */
    char big[600]; memset(big, 'a', sizeof(big) - 1); big[sizeof(big) - 1] = 0;
    char url[700]; snprintf(url, sizeof(url), "http://%s/", big);
    CHECK(get(url, &r) == NET_HTTP_ERR_URL);
    snprintf(url, sizeof(url), "http://h/%s", big);
    CHECK(get(url, &r) == NET_HTTP_ERR_URL);

    REPORT("net_http");
}
