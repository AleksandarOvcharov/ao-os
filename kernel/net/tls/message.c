/* Handshake messages: reassembly from records, the running transcript hash
 * and a bounds-checked reader for their fields. */
#include "tls_internal.h"

void tls_message_reset(void) {
    tls_shake_t* h = tls_shake();
    h->have = h->taken = 0;
    sha256_init(&h->transcript);
    sha512_init(&h->transcript384, 1);
}

void tls_transcript_add(const uint8_t* data, size_t len) {
    tls_shake_t* h = tls_shake();
    sha256_update(&h->transcript, data, len);
    sha512_update(&h->transcript384, data, len);
}

void tls_transcript_hash(uint8_t out[32]) {
    tls_shake_t* h = tls_shake();
    sha256_t copy = h->transcript;
    sha256_final(&copy, out);
}

size_t tls12_transcript_hash(uint8_t out[48]) {
    tls_shake_t* h = tls_shake();
    if (tls_suite_hash(tls_hs->suite) == HASH_SHA256) {
        tls_transcript_hash(out);
        return 32;
    }
    sha512_t copy = h->transcript384;
    sha512_final(&copy, out, 1);
    return 48;
}

int tls_messages_pending(void) { return tls_shake()->have != tls_shake()->taken; }

int tls_next_message(uint8_t* type, uint8_t** msg, uint32_t* len) {
    tls_shake_t* h = tls_shake();
    if (h->taken) {
        for (uint32_t i = h->taken; i < h->have; i++) h->buf[i - h->taken] = h->buf[i];
        h->have -= h->taken;
        h->taken = 0;
    }
    for (;;) {
        if (h->have >= 4) {
            uint32_t n = 4 + (((uint32_t)h->buf[1] << 16) | ((uint32_t)h->buf[2] << 8) | h->buf[3]);
            if (n > TLS_HS_BUFFER) return tls_fail("handshake message too large");
            if (h->have >= n) {
                *type = h->buf[0]; *msg = h->buf; *len = n;
                h->taken = n;
                return 0;
            }
        }
        uint8_t rtype, *data;
        uint32_t dlen;
        int r = tls_record_read(tls_hs, &rtype, &data, &dlen, TLS_HS_TIMEOUT);
        if (r == 0) return tls_fail("the server stopped answering during the handshake");
        if (r < 0) return tls_fail("connection closed during the handshake");
        if (rtype == REC_ALERT) {
            /* TLS 1.2 servers send warnings, e.g. about the server name. */
            if (!tls_hs->encrypt_in && dlen == 2 && data[0] == 1 && data[1] != 0) continue;
            return tls_fail("the server refused the handshake (no common version, cipher or key exchange)");
        }
        if (rtype != REC_HANDSHAKE) return tls_fail("unexpected record during the handshake");
        if (dlen > TLS_HS_BUFFER - h->have) return tls_fail("handshake message too large");
        memcpy(h->buf + h->have, data, dlen);
        h->have += dlen;
    }
}

const uint8_t* tls_take(reader_t* r, size_t n) {
    static const uint8_t zeros[256];
    if (r->bad || (size_t)(r->end - r->p) < n) { r->bad = 1; return zeros; }
    const uint8_t* p = r->p;
    r->p += n;
    return p;
}

uint32_t tls_number(reader_t* r, int bytes) {
    const uint8_t* p = tls_take(r, (size_t)bytes);
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++) v = (v << 8) | p[i];
    return v;
}
