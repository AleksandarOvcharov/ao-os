/* The TLS 1.3 handshake, client side: X25519, one round trip, no session
 * resumption, no client certificate. */
#include "tls_internal.h"
#include "rtc.h"

#define HS_CLIENT_HELLO         1
#define HS_SERVER_HELLO         2
#define HS_ENCRYPTED_EXTENSIONS 8
#define HS_CERTIFICATE          11
#define HS_CERTIFICATE_REQUEST  13
#define HS_CERTIFICATE_VERIFY   15
#define HS_FINISHED             20

#define HS_BUFFER   32768
#define TIMEOUT     1500      /* 15 s per record */

static uint8_t buf[HS_BUFFER];       /* handshake messages being reassembled */
static uint32_t have, taken;
static uint8_t cert_msg[HS_BUFFER];  /* certificates are parsed in place */
static cert_t certs[TLS_MAX_CERTS];
static sha256_t transcript;

static void transcript_hash(uint8_t out[32]) {
    sha256_t copy = transcript;
    sha256_final(&copy, out);
}

/* The next handshake message, header included, not yet hashed. */
static int next_message(uint8_t* type, uint8_t** msg, uint32_t* len) {
    if (taken) {
        for (uint32_t i = taken; i < have; i++) buf[i - taken] = buf[i];
        have -= taken;
        taken = 0;
    }
    for (;;) {
        if (have >= 4) {
            uint32_t n = 4 + (((uint32_t)buf[1] << 16) | ((uint32_t)buf[2] << 8) | buf[3]);
            if (n > HS_BUFFER) return tls_fail("handshake message too large");
            if (have >= n) {
                *type = buf[0]; *msg = buf; *len = n;
                taken = n;
                return 0;
            }
        }
        uint8_t rtype, *data;
        uint32_t dlen;
        int r = tls_record_read(&rtype, &data, &dlen, TIMEOUT);
        if (r == 0) return tls_fail("the server stopped answering during the handshake");
        if (r < 0) return tls_fail("connection closed during the handshake");
        if (rtype == REC_ALERT) return tls_fail("the server refused the handshake (needs TLS 1.3 and X25519)");
        if (rtype != REC_HANDSHAKE) return tls_fail("unexpected record during the handshake");
        if (dlen > HS_BUFFER - have) return tls_fail("handshake message too large");
        memcpy(buf + have, data, dlen);
        have += dlen;
    }
}

/* ── ClientHello ─────────────────────────────────────────────────────── */

static uint8_t* put16(uint8_t* p, uint32_t v) { *p++ = (uint8_t)(v >> 8); *p++ = (uint8_t)v; return p; }

static uint8_t* put_bytes(uint8_t* p, const void* data, size_t n) { memcpy(p, data, n); return p + n; }

static uint32_t client_hello(uint8_t* out, const char* host, const uint8_t* random,
                             const uint8_t* session, const uint8_t* share) {
    size_t hlen = strlen(host);
    uint8_t* p = out + 4;
    p = put16(p, 0x0303);
    p = put_bytes(p, random, 32);
    *p++ = 32;
    p = put_bytes(p, session, 32);
    p = put16(p, 4);
    p = put16(p, SUITE_CHACHA20);
    p = put16(p, SUITE_AES128_GCM);
    *p++ = 1; *p++ = 0;                              /* no compression */

    uint8_t* ext_len = p;
    p += 2;
    uint8_t address[4];
    if (!tls_parse_ipv4(host, address)) {            /* server_name: names only */
        if (hlen && host[hlen - 1] == '.') hlen--;
        p = put16(p, 0);
        p = put16(p, (uint32_t)hlen + 5);
        p = put16(p, (uint32_t)hlen + 3);
        *p++ = 0;
        p = put16(p, (uint32_t)hlen);
        p = put_bytes(p, host, hlen);
    }

    static const uint8_t fixed[] = {
        0x00,0x2b, 0x00,0x03, 0x02, 0x03,0x04,                  /* supported_versions: 1.3 */
        0x00,0x0a, 0x00,0x04, 0x00,0x02, 0x00,0x1d,             /* supported_groups: x25519 */
        0x00,0x0d, 0x00,0x14, 0x00,0x12,                        /* signature_algorithms */
            0x04,0x03, 0x05,0x03, 0x08,0x04, 0x08,0x05, 0x08,0x06,
            0x04,0x01, 0x05,0x01, 0x06,0x01, 0x06,0x03,
        0x00,0x10, 0x00,0x0b, 0x00,0x09, 0x08,'h','t','t','p','/','1','.','1',   /* ALPN */
        0x00,0x33, 0x00,0x26, 0x00,0x24, 0x00,0x1d, 0x00,0x20   /* key_share: x25519 */
    };
    p = put_bytes(p, fixed, sizeof(fixed));
    p = put_bytes(p, share, 32);
    put16(ext_len, (uint32_t)(p - ext_len - 2));

    uint32_t body = (uint32_t)(p - out - 4);
    out[0] = HS_CLIENT_HELLO;
    out[1] = 0; out[2] = (uint8_t)(body >> 8); out[3] = (uint8_t)body;
    return body + 4;
}

/* ── ServerHello ─────────────────────────────────────────────────────── */

typedef struct { const uint8_t* p; const uint8_t* end; int bad; } reader_t;

static const uint8_t* take(reader_t* r, size_t n) {
    static const uint8_t zeros[64];
    if (r->bad || (size_t)(r->end - r->p) < n) { r->bad = 1; return zeros; }
    const uint8_t* p = r->p;
    r->p += n;
    return p;
}

static uint32_t number(reader_t* r, int bytes) {
    const uint8_t* p = take(r, (size_t)bytes);
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++) v = (v << 8) | p[i];
    return v;
}

static int server_hello(const uint8_t* msg, uint32_t len, const uint8_t* session,
                        uint16_t* suite, uint8_t share[32]) {
    static const uint8_t retry[8] = {0xcf,0x21,0xad,0x74,0xe5,0x9a,0x61,0x11};
    reader_t r = { msg + 4, msg + len, 0 };
    number(&r, 2);
    if (memcmp(take(&r, 32), retry, 8) == 0) return tls_fail("the server wants a key exchange other than X25519");
    if (number(&r, 1) != 32 || memcmp(take(&r, 32), session, 32) != 0) return tls_fail("the server does not offer TLS 1.3");
    *suite = (uint16_t)number(&r, 2);
    if (*suite != SUITE_CHACHA20 && *suite != SUITE_AES128_GCM) return tls_fail("no common cipher suite");
    number(&r, 1);

    int version = 0, key = 0;
    uint32_t total = number(&r, 2);
    reader_t ext = { r.p, r.p + total, r.bad || total > (uint32_t)(r.end - r.p) };
    while (!ext.bad && ext.p < ext.end) {
        uint32_t type = number(&ext, 2), n = number(&ext, 2);
        reader_t body = { ext.p, ext.p + n, 0 };
        take(&ext, n);
        if (ext.bad) break;
        if (type == 0x2b) version = number(&body, 2) == 0x0304;
        if (type == 0x33 && number(&body, 2) == 0x001d && number(&body, 2) == 32) {
            memcpy(share, take(&body, 32), 32);
            key = !body.bad;
        }
    }
    if (ext.bad) return tls_fail("malformed ServerHello");
    if (!version || !key) return tls_fail("the server does not offer TLS 1.3");
    return 0;
}

/* ── Server authentication ───────────────────────────────────────────── */

static uint64_t now(void) {
    rtc_time_t t;
    rtc_read(&t);                                    /* the clock is taken as UTC */
    return ((((((uint64_t)t.year * 100 + t.month) * 100 + t.day) * 100 + t.hour) * 100
             + t.minute) * 100) + t.second;
}

/* Parses the Certificate message into certs[]; returns how many. */
static int read_certificates(const uint8_t* msg, uint32_t len) {
    memcpy(cert_msg, msg, len);
    reader_t r = { cert_msg + 4, cert_msg + len, 0 };
    take(&r, number(&r, 1));                         /* request context */
    uint32_t list = number(&r, 3);
    if (r.bad || list != (uint32_t)(r.end - r.p)) return tls_fail("malformed certificate list");
    int count = 0;
    while (!r.bad && r.p < r.end) {
        uint32_t n = number(&r, 3);
        const uint8_t* der = r.p;
        if ((size_t)(r.end - r.p) < n) return tls_fail("malformed certificate list");
        r.p += n;
        take(&r, number(&r, 2));                     /* per-certificate extensions */
        if (count < TLS_MAX_CERTS && x509_parse(der, n, &certs[count]) == 0) count++;
        else if (count == 0) return tls_fail("cannot read the server's certificate");
    }
    return count ? count : tls_fail("the server sent no certificate");
}

/* CertificateVerify signs 64 spaces, a label, a zero and the transcript. */
static int check_certificate_verify(const uint8_t* msg, uint32_t len, const uint8_t th[32]) {
    static const char label[] = "TLS 1.3, server CertificateVerify";
    uint8_t content[64 + sizeof(label) + 32];
    memset(content, ' ', 64);
    memcpy(content + 64, label, sizeof(label));
    memcpy(content + 64 + sizeof(label), th, 32);

    reader_t r = { msg + 4, msg + len, 0 };
    uint16_t alg = (uint16_t)number(&r, 2);
    uint32_t n = number(&r, 2);
    span_t sig = { r.p, n };
    take(&r, n);
    /* PKCS#1 v1.5 is for certificates only in TLS 1.3. */
    if (r.bad || (alg & 0xff) == 0x01 ||
        tls_check_signature(&certs[0].key, alg, content, sizeof(content), sig) != 0)
        return tls_fail("the server could not prove it owns its certificate");
    return 0;
}

/* ── The exchange ────────────────────────────────────────────────────── */

int tls_handshake(const char* host) {
    uint8_t random[32], session[32], priv[32], share[32], peer[32], shared[32];
    static uint8_t hello[512];
    uint8_t type, *msg;
    uint32_t len;

    if (strlen(host) == 0 || strlen(host) > 200) return tls_fail("bad host name");
    have = taken = 0;
    if (random_bytes(random, 32) || random_bytes(session, 32) || random_bytes(priv, 32))
        return tls_fail("no secure random numbers on this machine");
    x25519_base(share, priv);

    sha256_init(&transcript);
    uint32_t hello_len = client_hello(hello, host, random, session, share);
    sha256_update(&transcript, hello, hello_len);
    if (tls_record_write(REC_HANDSHAKE, hello, hello_len)) return -1;

    if (next_message(&type, &msg, &len)) return -1;
    if (type != HS_SERVER_HELLO) return tls_fail("expected ServerHello");
    if (server_hello(msg, len, session, &tls_conn.suite, peer)) return -1;
    sha256_update(&transcript, msg, len);
    if (have != taken) return tls_fail("data after ServerHello");

    x25519(shared, priv, peer);
    uint8_t any = 0;
    for (int i = 0; i < 32; i++) any |= shared[i];
    if (!any) return tls_fail("bad key share from the server");

    uint8_t th[32], client_hs[32], server_hs[32], master[32], client_app[32], server_app[32];
    transcript_hash(th);
    tls_handshake_secrets(shared, th, client_hs, server_hs, master);
    tls_set_traffic(&tls_conn.in, server_hs, tls_conn.suite);
    tls_set_traffic(&tls_conn.out, client_hs, tls_conn.suite);
    tls_conn.encrypt_in = 1;
    tls_conn.encrypt_out = 1;

    if (next_message(&type, &msg, &len)) return -1;
    if (type != HS_ENCRYPTED_EXTENSIONS) return tls_fail("expected EncryptedExtensions");
    sha256_update(&transcript, msg, len);

    int wants_certificate = 0;
    if (next_message(&type, &msg, &len)) return -1;
    if (type == HS_CERTIFICATE_REQUEST) {
        wants_certificate = 1;
        sha256_update(&transcript, msg, len);
        if (next_message(&type, &msg, &len)) return -1;
    }
    if (type != HS_CERTIFICATE) return tls_fail("expected Certificate");
    sha256_update(&transcript, msg, len);
    int count = read_certificates(msg, len);
    if (count < 0) return -1;
    if (tls_verify_chain(certs, count, host, now())) return -1;

    if (next_message(&type, &msg, &len)) return -1;
    if (type != HS_CERTIFICATE_VERIFY) return tls_fail("expected CertificateVerify");
    transcript_hash(th);
    if (check_certificate_verify(msg, len, th)) return -1;
    sha256_update(&transcript, msg, len);

    if (next_message(&type, &msg, &len)) return -1;
    uint8_t mac[32];
    transcript_hash(th);
    tls_finished_mac(server_hs, th, mac);
    if (type != HS_FINISHED || len != 36 || !crypto_equal(mac, msg + 4, 32))
        return tls_fail("the handshake was tampered with");
    sha256_update(&transcript, msg, len);
    if (have != taken) return tls_fail("data after Finished");

    transcript_hash(th);
    tls_application_secrets(master, th, client_app, server_app);

    if (wants_certificate) {                         /* answer: we have none */
        static const uint8_t none[8] = {HS_CERTIFICATE, 0, 0, 4, 0, 0, 0, 0};
        sha256_update(&transcript, none, sizeof(none));
        if (tls_record_write(REC_HANDSHAKE, none, sizeof(none))) return -1;
    }
    uint8_t finished[36] = {HS_FINISHED, 0, 0, 32};
    transcript_hash(th);
    tls_finished_mac(client_hs, th, finished + 4);
    if (tls_record_write(REC_HANDSHAKE, finished, sizeof(finished))) return -1;

    tls_set_traffic(&tls_conn.in, server_app, tls_conn.suite);
    tls_set_traffic(&tls_conn.out, client_app, tls_conn.suite);
    memset(priv, 0, sizeof(priv));
    memset(shared, 0, sizeof(shared));
    return 0;
}
