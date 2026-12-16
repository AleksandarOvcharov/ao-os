/* TLS records over TCP: framing, and AEAD protection once keys exist. */
#include "tls_internal.h"
#include "net.h"
#include "timer.h"

#define MAX_PLAIN   16384
#define MAX_CIPHER  (16384 + 256)

tls_conn_t tls_conn;

static uint8_t rx[5 + MAX_CIPHER];
static uint32_t rx_len;            /* bytes of the current record so far */
static uint8_t tx[5 + MAX_PLAIN + 1 + 16];

void tls_record_reset(void) { rx_len = 0; }

static void make_nonce(const traffic_t* t, uint8_t nonce[12]) {
    memcpy(nonce, t->iv, 12);
    for (int i = 0; i < 8; i++) nonce[11 - i] ^= (uint8_t)(t->seq >> (8 * i));
}

/* Collects `want` bytes of the record; keeps what it has across timeouts.
 * 1 = complete, 0 = timeout, -1 = TCP closed. */
static int fill(uint32_t want, uint32_t deadline) {
    while (rx_len < want) {
        uint32_t now = timer_get_ticks();
        uint32_t left = (int32_t)(deadline - now) > 0 ? deadline - now : 0;
        int n = net_tcp_read(tls_conn.tcp, rx + rx_len, want - rx_len, left);
        if (n < 0) return -1;
        if (n == 0) return 0;
        rx_len += (uint32_t)n;
    }
    return 1;
}

int tls_record_read(uint8_t* type, uint8_t** data, uint32_t* len, uint32_t timeout_ticks) {
    uint32_t deadline = timer_get_ticks() + timeout_ticks;
    for (;;) {
        int r = fill(5, deadline);
        if (r <= 0) return r;
        uint32_t n = ((uint32_t)rx[3] << 8) | rx[4];
        if (rx[1] != 3 || n == 0 || n > MAX_CIPHER) { tls_fail("the server does not speak TLS"); return -2; }
        r = fill(5 + n, deadline);
        if (r <= 0) return r;
        rx_len = 0;

        uint8_t* body = rx + 5;
        if (rx[0] == REC_CCS) continue;                  /* compatibility filler */
        if (!tls_conn.encrypt_in) {
            if (n > MAX_PLAIN) { tls_fail("oversized record"); return -2; }
            *type = rx[0]; *data = body; *len = n;
            return 1;
        }
        if (rx[0] != REC_DATA || n < 17) { tls_fail("unprotected record after the handshake began"); return -2; }

        uint8_t nonce[12];
        make_nonce(&tls_conn.in, nonce);
        uint32_t plen = n - 16;
        int bad = tls_conn.suite == SUITE_AES128_GCM
            ? aes_gcm_open(tls_conn.in.key, nonce, rx, 5, body, plen, body + plen)
            : chacha_poly_open(tls_conn.in.key, nonce, rx, 5, body, plen, body + plen);
        if (bad) { tls_fail("record failed its integrity check"); return -2; }
        tls_conn.in.seq++;

        while (plen && body[plen - 1] == 0) plen--;      /* padding, then the real type */
        if (plen == 0 || plen - 1 > MAX_PLAIN) { tls_fail("malformed record"); return -2; }
        *type = body[plen - 1]; *data = body; *len = plen - 1;
        return 1;
    }
}

int tls_record_write(uint8_t type, const void* data, uint32_t len) {
    const uint8_t* p = (const uint8_t*)data;
    do {
        uint32_t n = len > MAX_PLAIN ? MAX_PLAIN : len;
        uint32_t total;
        memcpy(tx + 5, p, n);
        tx[1] = 3; tx[2] = 3;
        if (!tls_conn.encrypt_out) {
            tx[0] = type;
            tx[2] = 1;                                   /* ClientHello compatibility */
            total = n;
        } else {
            tx[0] = REC_DATA;
            tx[5 + n] = type;
            total = n + 1 + 16;
        }
        tx[3] = (uint8_t)(total >> 8); tx[4] = (uint8_t)total;
        if (tls_conn.encrypt_out) {
            uint8_t nonce[12];
            make_nonce(&tls_conn.out, nonce);
            if (tls_conn.suite == SUITE_AES128_GCM)
                aes_gcm_seal(tls_conn.out.key, nonce, tx, 5, tx + 5, n + 1, tx + 5 + n + 1);
            else
                chacha_poly_seal(tls_conn.out.key, nonce, tx, 5, tx + 5, n + 1, tx + 5 + n + 1);
            tls_conn.out.seq++;
        }
        if (net_tcp_write(tls_conn.tcp, tx, 5 + total) != (int)(5 + total)) return tls_fail("send failed");
        p += n;
        len -= n;
    } while (len);
    return 0;
}
