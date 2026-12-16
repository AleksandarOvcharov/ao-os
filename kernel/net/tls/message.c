/* Handshake messages: reassembly from records, the running transcript hash
 * and a bounds-checked reader for their fields. */
#include "tls_internal.h"

static uint8_t buf[TLS_HS_BUFFER];       /* messages being reassembled */
static uint32_t have, taken;
static sha256_t transcript;
static sha512_t transcript384;          /* for TLS 1.2 suites with SHA-384 */

void tls_message_reset(void) {
    have = taken = 0;
    sha256_init(&transcript);
    sha512_init(&transcript384, 1);
}

void tls_transcript_add(const uint8_t* data, size_t len) {
    sha256_update(&transcript, data, len);
    sha512_update(&transcript384, data, len);
}

void tls_transcript_hash(uint8_t out[32]) {
    sha256_t copy = transcript;
    sha256_final(&copy, out);
}

size_t tls12_transcript_hash(uint8_t out[48]) {
    if (tls_suite_hash(tls_hs->suite) == HASH_SHA256) {
        tls_transcript_hash(out);
        return 32;
    }
    sha512_t copy = transcript384;
    sha512_final(&copy, out, 1);
    return 48;
}

int tls_messages_pending(void) { return have != taken; }

int tls_next_message(uint8_t* type, uint8_t** msg, uint32_t* len) {
    if (taken) {
        for (uint32_t i = taken; i < have; i++) buf[i - taken] = buf[i];
        have -= taken;
        taken = 0;
    }
    for (;;) {
        if (have >= 4) {
            uint32_t n = 4 + (((uint32_t)buf[1] << 16) | ((uint32_t)buf[2] << 8) | buf[3]);
            if (n > TLS_HS_BUFFER) return tls_fail("handshake message too large");
            if (have >= n) {
                *type = buf[0]; *msg = buf; *len = n;
                taken = n;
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
        if (dlen > TLS_HS_BUFFER - have) return tls_fail("handshake message too large");
        memcpy(buf + have, data, dlen);
        have += dlen;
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
