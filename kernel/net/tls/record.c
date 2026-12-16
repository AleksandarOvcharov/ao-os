/* TLS records over TCP: framing, and AEAD protection once keys exist, in the
 * form of TLS 1.3 or 1.2. */
#include "tls_internal.h"
#include "net.h"
#include "timer.h"

#define MAX_PLAIN   16384
#define MAX_CIPHER  (16384 + 256)

tls_conn_t tls_conn;

static uint8_t rx[5 + MAX_CIPHER];
static uint32_t rx_len;            /* bytes of the current record so far */
static uint8_t tx[5 + 8 + MAX_PLAIN + 1 + 16];

void tls_record_reset(void) { rx_len = 0; }

static void make_nonce(const traffic_t* t, uint8_t nonce[12]) {
    memcpy(nonce, t->iv, 12);
    for (int i = 0; i < 8; i++) nonce[11 - i] ^= (uint8_t)(t->seq >> (8 * i));
}

static void put_seq(uint8_t out[8], uint64_t seq) {
    for (int i = 0; i < 8; i++) out[i] = (uint8_t)(seq >> (56 - 8 * i));
}

static void seal(const uint8_t* key, const uint8_t* nonce, const uint8_t* aad, size_t aad_len,
                 uint8_t* data, size_t len) {
    if (tls_suite_is_gcm(tls_conn.suite)) aes_gcm_seal(key, tls_key_length(tls_conn.suite), nonce, aad, aad_len, data, len, data + len);
    else chacha_poly_seal(key, nonce, aad, aad_len, data, len, data + len);
}

static int open_sealed(const uint8_t* key, const uint8_t* nonce, const uint8_t* aad, size_t aad_len,
                       uint8_t* data, size_t len) {
    return tls_suite_is_gcm(tls_conn.suite)
        ? aes_gcm_open(key, tls_key_length(tls_conn.suite), nonce, aad, aad_len, data, len, data + len)
        : chacha_poly_open(key, nonce, aad, aad_len, data, len, data + len);
}

/* TLS 1.2 (RFC 5288, 7905). AES-GCM records carry 8 bytes of the nonce in
 * front of the data; the sequence number, type and length are authenticated. */
static size_t explicit_nonce(void) { return tls_suite_is_gcm(tls_conn.suite) ? 8 : 0; }

static void nonce12(const traffic_t* t, const uint8_t* carried, uint8_t nonce[12]) {
    if (!explicit_nonce()) { make_nonce(t, nonce); return; }
    memcpy(nonce, t->iv, 4);
    memcpy(nonce + 4, carried, 8);
}

static void aad12(uint8_t aad[13], uint64_t seq, uint8_t type, uint32_t len) {
    put_seq(aad, seq);
    aad[8] = type;
    aad[9] = 3; aad[10] = 3;
    aad[11] = (uint8_t)(len >> 8); aad[12] = (uint8_t)len;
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

/* Decrypts the protected record of n bytes in rx. */
static int open13(uint32_t n, uint8_t* type, uint8_t** data, uint32_t* len) {
    uint8_t* body = rx + 5;
    if (rx[0] != REC_DATA || n < 17) { tls_fail("unprotected record after the handshake began"); return -2; }

    uint8_t nonce[12];
    make_nonce(&tls_conn.in, nonce);
    uint32_t plen = n - 16;
    if (open_sealed(tls_conn.in.key, nonce, rx, 5, body, plen)) { tls_fail("record failed its integrity check"); return -2; }
    tls_conn.in.seq++;

    while (plen && body[plen - 1] == 0) plen--;      /* padding, then the real type */
    if (plen == 0 || plen - 1 > MAX_PLAIN) { tls_fail("malformed record"); return -2; }
    *type = body[plen - 1]; *data = body; *len = plen - 1;
    return 1;
}

static int open12(uint32_t n, uint8_t* type, uint8_t** data, uint32_t* len) {
    size_t extra = explicit_nonce();
    uint8_t* body = rx + 5 + extra;
    if (n < extra + 16 || n - extra - 16 > MAX_PLAIN) { tls_fail("malformed record"); return -2; }
    uint32_t plen = n - (uint32_t)extra - 16;

    uint8_t nonce[12], aad[13];
    nonce12(&tls_conn.in, rx + 5, nonce);
    aad12(aad, tls_conn.in.seq, rx[0], plen);
    if (open_sealed(tls_conn.in.key, nonce, aad, sizeof(aad), body, plen)) { tls_fail("record failed its integrity check"); return -2; }
    tls_conn.in.seq++;
    *type = rx[0]; *data = body; *len = plen;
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
        /* TLS 1.3 sends ChangeCipherSpec as filler; in 1.2 it matters. */
        if (rx[0] == REC_CCS && tls_conn.version != 0x0303) continue;
        if (!tls_conn.encrypt_in) {
            if (n > MAX_PLAIN) { tls_fail("oversized record"); return -2; }
            *type = rx[0]; *data = body; *len = n;
            return 1;
        }
        return tls_conn.version == 0x0303 ? open12(n, type, data, len) : open13(n, type, data, len);
    }
}

int tls_record_write(uint8_t type, const void* data, uint32_t len) {
    const uint8_t* p = (const uint8_t*)data;
    do {
        uint32_t n = len > MAX_PLAIN ? MAX_PLAIN : len;
        uint32_t total;
        int tls12 = tls_conn.version == 0x0303;
        size_t extra = (tls_conn.encrypt_out && tls12) ? explicit_nonce() : 0;
        memcpy(tx + 5 + extra, p, n);
        tx[0] = type;
        tx[1] = 3; tx[2] = 3;
        if (!tls_conn.encrypt_out) {
            if (type == REC_HANDSHAKE && p[0] == HS_CLIENT_HELLO) tx[2] = 1;   /* compatibility */
            total = n;
        } else if (tls12) {
            total = (uint32_t)extra + n + 16;
        } else {
            tx[0] = REC_DATA;
            tx[5 + n] = type;
            total = n + 1 + 16;
        }
        tx[3] = (uint8_t)(total >> 8); tx[4] = (uint8_t)total;
        if (tls_conn.encrypt_out) {
            uint8_t nonce[12], aad[13];
            if (tls12) {
                if (extra) put_seq(tx + 5, tls_conn.out.seq);
                nonce12(&tls_conn.out, tx + 5, nonce);
                aad12(aad, tls_conn.out.seq, type, n);
                seal(tls_conn.out.key, nonce, aad, sizeof(aad), tx + 5 + extra, n);
            } else {
                make_nonce(&tls_conn.out, nonce);
                seal(tls_conn.out.key, nonce, tx, 5, tx + 5, n + 1);
            }
            tls_conn.out.seq++;
        }
        if (net_tcp_write(tls_conn.tcp, tx, 5 + total) != (int)(5 + total)) return tls_fail("send failed");
        p += n;
        len -= n;
    } while (len);
    return 0;
}
