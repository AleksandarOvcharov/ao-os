/* The connection under an HTTP exchange: plain TCP, or TLS for https. */
#include "http_internal.h"
#include "tls.h"

int stream_open(stream_t* s, int secure, const char* host, net_host_t* to, uint16_t port) {
    s->secure = secure;
    if (secure) {
        s->tcp = tls_open(host, to, port);          /* the TLS handle */
        return s->tcp < 0 ? NET_HTTP_ERR_TLS : 0;
    }
    s->tcp = net_tcp_open(to, port);
    return s->tcp < 0 ? NET_HTTP_ERR_CONNECT : 0;
}

int stream_write(stream_t* s, const void* data, uint32_t len) {
    if (s->secure) return tls_write(s->tcp, data, len);
    return net_tcp_write(s->tcp, data, len) == (int)len ? 0 : -1;
}

int stream_read(stream_t* s, void* buf, uint32_t max, uint32_t timeout_ticks) {
    if (s->secure) return tls_read(s->tcp, buf, max, timeout_ticks);
    int n = net_tcp_read(s->tcp, buf, max, timeout_ticks);
    return n < 0 ? -1 : n;
}

void stream_close(stream_t* s) {
    if (s->secure) tls_close(s->tcp);
    else net_tcp_release(s->tcp);
}
