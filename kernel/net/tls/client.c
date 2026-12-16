/* The public TLS interface. */
#include "tls_internal.h"
#include "net.h"

static const char* error = "";
static int is_open;
static const uint8_t* pending;       /* decrypted data not yet handed out */
static uint32_t pending_len;
static int finished;                 /* 0, -1 closed properly, -2 failed */

int tls_fail(const char* why) {
    if (!error[0]) error = why;
    return -1;
}

const char* tls_error(void) { return error[0] ? error : "no error"; }

static void shut(void) {
    if (is_open) net_tcp_release(tls_conn.tcp);
    is_open = 0;
    memset(&tls_conn, 0, sizeof(tls_conn));
}

int tls_open(const char* host, uint32_t ip, uint16_t port) {
    tls_close();
    error = "";
    int handle = net_tcp_open(ip, port);
    if (handle < 0) return tls_fail("could not connect");
    memset(&tls_conn, 0, sizeof(tls_conn));
    tls_conn.tcp = handle;
    is_open = 1;
    pending_len = 0;
    finished = 0;
    tls_record_reset();
    if (tls_handshake(host) != 0) {
        shut();
        return -1;
    }
    return 0;
}

int tls_write(const void* data, uint32_t len) {
    if (!is_open || finished == -2) return tls_fail("not connected");
    return tls_record_write(REC_DATA, data, len);
}

/* NewSessionTicket is ignored; KeyUpdate switches the keys. */
static int post_handshake(const uint8_t* p, uint32_t len) {
    while (len >= 4) {
        uint32_t n = 4 + (((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]);
        if (n > len) return 0;                       /* a long ticket split over records */
        /* 1.2 has no KeyUpdate; its HelloRequest (renegotiation) is ignored. */
        if (tls_conn.version == 0x0304 && p[0] == HS_KEY_UPDATE && n == 5) {
            tls_update_traffic(&tls_conn.in, tls_conn.suite);
            if (p[4] == 1) {                         /* and ours, if asked */
                static const uint8_t reply[5] = {24, 0, 0, 1, 0};
                if (tls_record_write(REC_HANDSHAKE, reply, sizeof(reply))) return -1;
                tls_update_traffic(&tls_conn.out, tls_conn.suite);
            }
        }
        p += n;
        len -= n;
    }
    return 0;
}

int tls_read(void* out, uint32_t max, uint32_t timeout_ticks) {
    if (!is_open) return -2;
    while (!pending_len) {
        if (finished) return finished;
        uint8_t type, *data;
        uint32_t len;
        int r = tls_record_read(&type, &data, &len, timeout_ticks);
        if (r == 0) return 0;
        if (r == -1) { tls_fail("connection cut off"); finished = -2; }
        else if (r < 0) finished = -2;
        else if (type == REC_DATA) { pending = data; pending_len = len; }
        else if (type == REC_HANDSHAKE) { if (post_handshake(data, len)) finished = -2; }
        else if (type == REC_ALERT && len == 2 && data[1] == 0) finished = -1;   /* close_notify */
        else { tls_fail("the server reported an error"); finished = -2; }
    }
    uint32_t n = pending_len < max ? pending_len : max;
    memcpy(out, pending, n);
    pending += n;
    pending_len -= n;
    return (int)n;
}

void tls_close(void) {
    if (!is_open) return;
    if (finished != -2) {
        static const uint8_t bye[2] = {1, 0};        /* warning, close_notify */
        const char* keep = error;
        tls_record_write(REC_ALERT, bye, sizeof(bye));
        error = keep;
    }
    shut();
}
