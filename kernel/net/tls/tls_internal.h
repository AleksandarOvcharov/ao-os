#ifndef TLS_INTERNAL_H
#define TLS_INTERNAL_H

/* Private to kernel/net/tls/.
 *
 *   client.c     the public API: connect, read, write, close
 *   handshake.c  the TLS 1.3 handshake
 *   record.c     record framing and encryption over TCP
 *   keys.c       the key schedule
 *   der.c        DER encoding primitives
 *   x509.c       certificate parsing
 *   verify.c     signatures, chain of trust, host name and dates
 *   roots.c      built-in root certificates (generated, tools/gen-roots.py) */

#include <stdint.h>
#include <stddef.h>
#include "tls.h"
#include "crypto.h"
#include "string.h"

/* Records the first failure for tls_error() and returns -1. */
int tls_fail(const char* why);

/* ── der.c ────────────────────────────────────────────────────────────── */
typedef struct { const uint8_t* p; size_t n; } span_t;

#define DER_BOOL     0x01
#define DER_INTEGER  0x02
#define DER_BITS     0x03
#define DER_OCTETS   0x04
#define DER_OID      0x06
#define DER_UTCTIME  0x17
#define DER_GENTIME  0x18
#define DER_SEQUENCE 0x30
#define DER_SET      0x31

/* Takes the next element off *in: its tag, contents and (if all is given)
 * the whole encoding. 0, or -1 if *in is malformed or empty. */
int der_next(span_t* in, uint8_t* tag, span_t* content, span_t* all);
/* Like der_next but the tag must match. */
int der_expect(span_t* in, uint8_t tag, span_t* content);
int span_is(span_t s, const void* bytes, size_t n);

/* ── x509.c ───────────────────────────────────────────────────────────── */
typedef enum { KEY_NONE, KEY_RSA, KEY_P256, KEY_P384 } key_type_t;

typedef struct {
    key_type_t type;
    span_t n, e;       /* RSA */
    span_t point;      /* EC, uncompressed */
} pubkey_t;

/* Signature algorithms, numbered like TLS signature schemes. */
#define SIG_RSA_SHA256     0x0401
#define SIG_RSA_SHA384     0x0501
#define SIG_RSA_SHA512     0x0601
#define SIG_ECDSA_SHA256   0x0403
#define SIG_ECDSA_SHA384   0x0503
#define SIG_ECDSA_SHA512   0x0603
#define SIG_PSS_SHA256     0x0804
#define SIG_PSS_SHA384     0x0805
#define SIG_PSS_SHA512     0x0806

typedef struct {
    span_t tbs;                     /* the signed part, header included */
    span_t signature;
    uint16_t sig_alg;               /* 0 = not supported */
    span_t issuer, subject;         /* encoded Names, compared byte for byte */
    uint64_t not_before, not_after; /* YYYYMMDDhhmmss */
    pubkey_t key;
    int is_ca;
    int path_len;                   /* -1 = unlimited */
    int has_key_usage, may_sign_certs;
    int has_eku, server_auth;
    span_t alt_names;               /* contents of subjectAltName */
    int refused;                    /* a constraint we cannot enforce */
} cert_t;

int x509_parse(const uint8_t* der, size_t len, cert_t* out);
/* SubjectPublicKeyInfo contents. */
int x509_parse_key(span_t spki, pubkey_t* out);

/* ── verify.c ─────────────────────────────────────────────────────────── */
/* 0 if sig is key's signature (scheme alg) over data. */
int tls_check_signature(const pubkey_t* key, uint16_t alg, const uint8_t* data, size_t len, span_t sig);
/* 1 if s is a dotted IPv4 address. */
int tls_parse_ipv4(const char* s, uint8_t out[4]);
int tls_host_matches(const cert_t* cert, const char* host);
#define TLS_MAX_CERTS 8
/* certs[0] is the server's own certificate; the rest may help to reach a
 * root. now is YYYYMMDDhhmmss. */
int tls_verify_chain(const cert_t* certs, int count, const char* host, uint64_t now);

/* ── roots.c ──────────────────────────────────────────────────────────── */
typedef struct {
    const char* name;
    const uint8_t* subject; uint16_t subject_len;   /* whole Name encoding */
    const uint8_t* spki;    uint16_t spki_len;      /* contents */
} tls_root_t;

extern const tls_root_t tls_roots[];
extern const int tls_root_count;

/* ── keys.c ───────────────────────────────────────────────────────────── */
#define SUITE_AES128_GCM  0x1301
#define SUITE_CHACHA20    0x1303

typedef struct {
    uint8_t secret[32];
    uint8_t key[32];
    uint8_t iv[12];
    uint64_t seq;
} traffic_t;

void tls_set_traffic(traffic_t* t, const uint8_t secret[32], uint16_t suite);
void tls_update_traffic(traffic_t* t, uint16_t suite);
/* From the ECDHE result and the hash of ClientHello..ServerHello. */
void tls_handshake_secrets(const uint8_t shared[32], const uint8_t transcript[32],
                           uint8_t client[32], uint8_t server[32], uint8_t master[32]);
/* From the master secret and the hash up to the server's Finished. */
void tls_application_secrets(const uint8_t master[32], const uint8_t transcript[32],
                             uint8_t client[32], uint8_t server[32]);
void tls_finished_mac(const uint8_t secret[32], const uint8_t transcript[32], uint8_t out[32]);

/* ── record.c ─────────────────────────────────────────────────────────── */
#define REC_CCS        20
#define REC_ALERT      21
#define REC_HANDSHAKE  22
#define REC_DATA       23

typedef struct {
    int tcp;                    /* net_tcp handle */
    uint16_t suite;
    int encrypt_in, encrypt_out;
    traffic_t in, out;
} tls_conn_t;

extern tls_conn_t tls_conn;

void tls_record_reset(void);
/* Next record, decrypted: 1 = got one, 0 = timeout, -1 = TCP closed,
 * -2 = error. *data stays valid until the next call. */
int tls_record_read(uint8_t* type, uint8_t** data, uint32_t* len, uint32_t timeout_ticks);
int tls_record_write(uint8_t type, const void* data, uint32_t len);

/* ── handshake.c ──────────────────────────────────────────────────────── */
int tls_handshake(const char* host);

#endif
