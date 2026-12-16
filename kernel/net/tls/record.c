/* TLS records over TCP: framing, and AEAD protection once keys exist, in the
 * form of TLS 1.3 or 1.2. */
#include "tls_internal.h"
#include "net.h"
#include "timer.h"

static void make_nonce(const traffic_t* t, uint8_t nonce[12]) {
    memcpy(nonce, t->iv, 12);
    for (int i = 0; i < 8; i++) nonce[11 - i] ^= (uint8_t)(t->seq >> (8 * i));
}

static void put_seq(uint8_t out[8], uint64_t seq) {
    for (int i = 0; i < 8; i++) out[i] = (uint8_t)(seq >> (56 - 8 * i));
}

static void seal(const tls_conn_t* c, const uint8_t* key, const uint8_t* nonce, const uint8_t* aad, size_t aad_len,
                 uint8_t* data, size_t len) {
    if (tls_suite_is_gcm(c->suite)) aes_gcm_seal(key, tls_key_length(c->suite), nonce, aad, aad_len, data, len, data + len);
    else chacha_poly_seal(key, nonce, aad, aad_len, data, len, data + len);
}

static int open_sealed(const tls_conn_t* c, const uint8_t* key, const uint8_t* nonce, const uint8_t* aad, size_t aad_len,
                       uint8_t* data, size_t len) {
    return tls_suite_is_gcm(c->suite)
        ? aes_gcm_open(key, tls_key_length(c->suite), nonce, aad, aad_len, data, len, data + len)
        : chacha_poly_open(key, nonce, aad, aad_len, data, len, data + len);
}

/* TLS 1.2 (RFC 5288, 7905). AES-GCM records carry 8 bytes of the nonce in
 * front of the data; the sequence number, type and length are authenticated. */
static size_t explicit_nonce(const tls_conn_t* c) { return tls_suite_is_gcm(c->suite) ? 8 : 0; }

static void nonce12(const tls_conn_t* c, const traffic_t* t, const uint8_t* carried, uint8_t nonce[12]) {
    if (!explicit_nonce(c)) { make_nonce(t, nonce); return; }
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
static int fill(tls_conn_t* c, uint32_t want, uint32_t deadline) {
    while (c->rx_len < want) {
        uint32_t now = timer_get_ticks();
        uint32_t left = (int32_t)(deadline - now) > 0 ? deadline - now : 0;
        int n = net_tcp_read(c->tcp, c->rx + c->rx_len, want - c->rx_len, left);
        if (n < 0) return -1;
        if (n == 0) return 0;
        c->rx_len += (uint32_t)n;
    }
    return 1;
}

/* Decrypts the protected record of n bytes in rx. */
static int open13(tls_conn_t* c, uint32_t n, uint8_t* type, uint8_t** data, uint32_t* len) {
    uint8_t* body = c->rx + 5;
    if (c->rx[0] != REC_DATA || n < 17) { tls_conn_fail(c, "unprotected record after the handshake began"); return -2; }

    uint8_t nonce[12];
    make_nonce(&c->in, nonce);
    uint32_t plen = n - 16;
    if (open_sealed(c, c->in.key, nonce, c->rx, 5, body, plen)) { tls_conn_fail(c, "record failed its integrity check"); return -2; }
    c->in.seq++;

    while (plen && body[plen - 1] == 0) plen--;      /* padding, then the real type */
    if (plen == 0 || plen - 1 > TLS_MAX_PLAIN) { tls_conn_fail(c, "malformed record"); return -2; }
    *type = body[plen - 1]; *data = body; *len = plen - 1;
    return 1;
}

static int open12(tls_conn_t* c, uint32_t n, uint8_t* type, uint8_t** data, uint32_t* len) {
    size_t extra = explicit_nonce(c);
    uint8_t* body = c->rx + 5 + extra;
    if (n < extra + 16 || n - extra - 16 > TLS_MAX_PLAIN) { tls_conn_fail(c, "malformed record"); return -2; }
    uint32_t plen = n - (uint32_t)extra - 16;

    uint8_t nonce[12], aad[13];
    nonce12(c, &c->in, c->rx + 5, nonce);
    aad12(aad, c->in.seq, c->rx[0], plen);
    if (open_sealed(c, c->in.key, nonce, aad, sizeof(aad), body, plen)) { tls_conn_fail(c, "record failed its integrity check"); return -2; }
    c->in.seq++;
    *type = c->rx[0]; *data = body; *len = plen;
    return 1;
}

int tls_record_read(tls_conn_t* c, uint8_t* type, uint8_t** data, uint32_t* len, uint32_t timeout_ticks) {
    uint32_t deadline = timer_get_ticks() + timeout_ticks;
    for (;;) {
        int r = fill(c, 5, deadline);
        if (r <= 0) return r;
        uint32_t n = ((uint32_t)c->rx[3] << 8) | c->rx[4];
        if (c->rx[1] != 3 || n == 0 || n > TLS_MAX_CIPHER) { tls_conn_fail(c, "the server does not speak TLS"); return -2; }
        r = fill(c, 5 + n, deadline);
        if (r <= 0) return r;
        c->rx_len = 0;

        uint8_t* body = c->rx + 5;
        /* TLS 1.3 sends ChangeCipherSpec as filler; in 1.2 it matters. */
        if (c->rx[0] == REC_CCS && c->version != 0x0303) continue;
        if (!c->encrypt_in) {
            if (n > TLS_MAX_PLAIN) { tls_conn_fail(c, "oversized record"); return -2; }
            *type = c->rx[0]; *data = body; *len = n;
            return 1;
        }
        return c->version == 0x0303 ? open12(c, n, type, data, len) : open13(c, n, type, data, len);
    }
}

int tls_record_write(tls_conn_t* c, uint8_t type, const void* data, uint32_t len) {
    const uint8_t* p = (const uint8_t*)data;
    do {
        uint32_t n = len > TLS_MAX_PLAIN ? TLS_MAX_PLAIN : len;
        uint32_t total;
        int tls12 = c->version == 0x0303;
        size_t extra = (c->encrypt_out && tls12) ? explicit_nonce(c) : 0;
        memcpy(c->tx + 5 + extra, p, n);
        c->tx[0] = type;
        c->tx[1] = 3; c->tx[2] = 3;
        if (!c->encrypt_out) {
            if (type == REC_HANDSHAKE && p[0] == HS_CLIENT_HELLO) c->tx[2] = 1;   /* compatibility */
            total = n;
        } else if (tls12) {
            total = (uint32_t)extra + n + 16;
        } else {
            c->tx[0] = REC_DATA;
            c->tx[5 + n] = type;
            total = n + 1 + 16;
        }
        c->tx[3] = (uint8_t)(total >> 8); c->tx[4] = (uint8_t)total;
        if (c->encrypt_out) {
            uint8_t nonce[12], aad[13];
            if (tls12) {
                if (extra) put_seq(c->tx + 5, c->out.seq);
                nonce12(c, &c->out, c->tx + 5, nonce);
                aad12(aad, c->out.seq, type, n);
                seal(c, c->out.key, nonce, aad, sizeof(aad), c->tx + 5 + extra, n);
            } else {
                make_nonce(&c->out, nonce);
                seal(c, c->out.key, nonce, c->tx, 5, c->tx + 5, n + 1);
            }
            c->out.seq++;
        }
        if (net_tcp_write(c->tcp, c->tx, 5 + total) != (int)(5 + total)) return tls_conn_fail(c, "send failed");
        p += n;
        len -= n;
    } while (len);
    return 0;
}
