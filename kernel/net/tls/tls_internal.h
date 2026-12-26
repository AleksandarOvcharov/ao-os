#ifndef TLS_INTERNAL_H
#define TLS_INTERNAL_H

/* Private to kernel/net/tls/.
 *
 *   client.c     the public API: connect, read, write, close
 *   handshake.c  hello, then TLS 1.3 or 1.2
 *   hello.c      ClientHello, ServerHello, ECDH keys
 *   message.c    handshake messages and the transcript
 *   certificate.c the server's Certificate message
 *   handshake13.c, handshake12.c  the rest of each handshake
 *   session.c    tickets, to resume a session later
 *   record.c     record framing and encryption over TCP
 *   keys.c       the key schedules
 *   der.c        DER encoding primitives
 *   x509.c       certificate parsing
 *   verify.c     signatures, chain of trust, host name and dates
 *   roots.c      built-in root certificates (generated, tools/gen-roots.py) */

#include <stdint.h>
#include <stddef.h>
#include "tls.h"
#include "crypto.h"
#include "string.h"

/* Records the failure of the handshake in progress and returns -1. */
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
    int has_key_usage, may_sign, may_sign_certs;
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
/* TLS 1.2 */
#define SUITE_ECDHE_ECDSA_AES128  0xC02B
#define SUITE_ECDHE_RSA_AES128    0xC02F
#define SUITE_ECDHE_ECDSA_AES256  0xC02C
#define SUITE_ECDHE_RSA_AES256    0xC030
#define SUITE_ECDHE_RSA_CHACHA    0xCCA8
#define SUITE_ECDHE_ECDSA_CHACHA  0xCCA9

static inline int tls_suite_is_gcm(uint16_t s) {
    return s == SUITE_AES128_GCM || s == SUITE_ECDHE_ECDSA_AES128 || s == SUITE_ECDHE_RSA_AES128 ||
           s == SUITE_ECDHE_ECDSA_AES256 || s == SUITE_ECDHE_RSA_AES256;
}

static inline size_t tls_key_length(uint16_t s) {
    return s == SUITE_AES128_GCM || s == SUITE_ECDHE_ECDSA_AES128 || s == SUITE_ECDHE_RSA_AES128 ? 16 : 32;
}

/* The hash of a TLS 1.2 suite's PRF and transcript. (The 1.3 suites here all
 * use SHA-256.) */
static inline hash_alg_t tls_suite_hash(uint16_t s) {
    return s == SUITE_ECDHE_ECDSA_AES256 || s == SUITE_ECDHE_RSA_AES256 ? HASH_SHA384 : HASH_SHA256;
}

typedef struct {
    uint8_t secret[32];
    uint8_t key[32];
    uint8_t iv[12];
    uint64_t seq;
} traffic_t;

void tls_set_traffic(traffic_t* t, const uint8_t secret[32], uint16_t suite);
void tls_update_traffic(traffic_t* t, uint16_t suite);
/* From the key of a resumed session (else zeros), the ECDHE result and the hash of ClientHello..ServerHello. */
void tls_handshake_secrets(const uint8_t psk[32], const uint8_t shared[32], const uint8_t transcript[32],
                           uint8_t client[32], uint8_t server[32], uint8_t master[32]);
/* From the master secret and the hash up to the server's Finished. */
void tls_application_secrets(const uint8_t master[32], const uint8_t transcript[32],
                             uint8_t client[32], uint8_t server[32]);
void tls_finished_mac(const uint8_t secret[32], const uint8_t transcript[32], uint8_t out[32]);
/* What later tickets are worth: from the master secret and the hash up to our Finished. */
void tls_resumption_secret(const uint8_t master[32], const uint8_t transcript[32], uint8_t out[32]);
/* The key that goes with one ticket. */
void tls_resumption_psk(const uint8_t secret[32], const uint8_t* nonce, size_t nonce_len, uint8_t out[32]);
/* Proves in ClientHello that we have the key; transcript: the hash of all that is before the binders. */
void tls_psk_binder(const uint8_t psk[32], const uint8_t transcript[32], uint8_t out[32]);
/* TLS 1.2: both directions' keys from the master secret. */
void tls12_set_keys(const uint8_t master[48], const uint8_t client_random[32],
                    const uint8_t server_random[32]);

/* ── session.c ────────────────────────────────────────────────────────── */
#define TLS_HOST_MAX    200
#define TLS_TICKET_MAX  1024      /* usual are 200 to 300; a larger one is not kept */
#define TLS_SESSIONS    32

typedef struct {
    uint16_t version;           /* 0x0303 or 0x0304, 0 = none */
    uint16_t suite, port;
    uint64_t owner;
    char host[TLS_HOST_MAX + 1];
    uint8_t secret[48];         /* 1.2: the master secret. 1.3: the ticket's key; in a connection, what those are made from */
    uint32_t verified;          /* tick when the certificate was checked */
    uint64_t not_after;         /* of that certificate */
    uint32_t received, life;    /* of the ticket, in ticks */
    uint32_t age_add;
    uint16_t ticket_len;
    uint8_t ticket[TLS_TICKET_MAX];
} tls_session_t;

extern tls_session_t tls_sessions[TLS_SESSIONS];
/* The newest session of s's owner, host and port, if any, moves to *s: nobody else can use it. */
void tls_session_take(tls_session_t* s);
void tls_session_keep(const tls_session_t* s, const uint8_t secret[48]);
void tls_session_release_owner(uint64_t owner);
/* NewSessionTicket. That of 1.3 is kept at once; one that is not right is left out. */
void tls_ticket13(tls_session_t* s, const uint8_t* msg, uint32_t len);
int  tls_ticket12(tls_session_t* s, const uint8_t* msg, uint32_t len);

/* ── record.c ─────────────────────────────────────────────────────────── */
#define REC_CCS        20
#define REC_ALERT      21
#define REC_HANDSHAKE  22
#define REC_DATA       23

#define TLS_MAX_PLAIN   16384
#define TLS_MAX_CIPHER  (16384 + 256)
#define TLS_RX_SIZE     (5 + TLS_MAX_CIPHER)
#define TLS_TX_SIZE     (5 + 8 + TLS_MAX_PLAIN + 1 + 16)

typedef struct {
    int used, open;
    uint64_t owner;             /* pid, 0 = the kernel */
    const char* error;          /* the first failure */
    int finished;               /* 0, -1 closed properly, -2 failed */
    const uint8_t* pending;     /* decrypted data not yet handed out */
    uint32_t pending_len;

    int tcp;                    /* net_tcp handle */
    uint16_t suite;
    uint16_t version;           /* 0x0303 or 0x0304, 0 before ServerHello */
    int encrypt_in, encrypt_out;
    traffic_t in, out;
    tls_session_t session;      /* the one offered, then the one that tickets belong to */
    uint32_t rx_len;            /* bytes of the current record so far */
    uint8_t* rx;                /* TLS_RX_SIZE bytes */
    uint8_t* tx;                /* TLS_TX_SIZE bytes */
} tls_conn_t;

/* ── client.c ─────────────────────────────────────────────────────────── */
typedef struct tls_shake tls_shake_t;
tls_shake_t* tls_shake(void);       /* this thread's handshake; 0: it is in none */
#define tls_hs (tls_shake()->conn)  /* and its connection */
int tls_conn_fail(tls_conn_t* c, const char* why);

/* ── record.c ─────────────────────────────────────────────────────────── */
/* Next record, decrypted: 1 = got one, 0 = timeout, -1 = TCP closed,
 * -2 = error. *data stays valid until the next read on c. */
int tls_record_read(tls_conn_t* c, uint8_t* type, uint8_t** data, uint32_t* len, uint32_t timeout_ticks);
int tls_record_write(tls_conn_t* c, uint8_t type, const void* data, uint32_t len);

/* ── message.c ────────────────────────────────────────────────────────── */
#define HS_CLIENT_HELLO         1
#define HS_SERVER_HELLO         2
#define HS_NEW_SESSION_TICKET   4
#define HS_ENCRYPTED_EXTENSIONS 8
#define HS_CERTIFICATE          11
#define HS_SERVER_KEY_EXCHANGE  12
#define HS_CERTIFICATE_REQUEST  13
#define HS_SERVER_HELLO_DONE    14
#define HS_CERTIFICATE_VERIFY   15
#define HS_CLIENT_KEY_EXCHANGE  16
#define HS_FINISHED             20
#define HS_KEY_UPDATE           24

#define TLS_HS_BUFFER   32768
#define TLS_HS_TIMEOUT  1500      /* 15 s per record */

void tls_message_reset(void);
/* The next handshake message, header included, not yet hashed. */
int tls_next_message(uint8_t* type, uint8_t** msg, uint32_t* len);
int tls_messages_pending(void);
void tls_transcript_add(const uint8_t* data, size_t len);
void tls_transcript_hash(uint8_t out[32]);              /* SHA-256 */
size_t tls12_transcript_hash(uint8_t out[48]);          /* the suite's hash; its length */

typedef struct { const uint8_t* p; const uint8_t* end; int bad; } reader_t;
/* n <= 256 bytes; zeros and r->bad once the input runs out. */
const uint8_t* tls_take(reader_t* r, size_t n);
uint32_t tls_number(reader_t* r, int bytes);

/* ── hello.c ──────────────────────────────────────────────────────────── */
#define GROUP_P256    0x0017
#define GROUP_P384    0x0018
#define TLS_POINT_MAX 97          /* an uncompressed P-384 point */
#define GROUP_X25519  0x001d

typedef struct {
    uint8_t random[32], session[32];
    uint8_t x_priv[32], x_pub[32];
    uint8_t p_priv[32], p_pub[65];
    uint8_t q_priv[48];             /* P-384, TLS 1.2 only: its public key is made on demand */
} tls_keys_t;

typedef struct {
    uint16_t version, suite;
    uint8_t random[32];
    int extended_master;            /* TLS 1.2, RFC 7627 */
    int resumed;                    /* it took our ticket */
    int ticket;                     /* TLS 1.2: a new one will follow */
    uint16_t group;                 /* TLS 1.3 key share */
    uint8_t share[65];
    uint32_t share_len;
} server_hello_t;

int tls_make_keys(tls_keys_t* k);
#define TLS_HELLO_MAX 2048
/* s: the session to resume, if its version is not 0. */
uint32_t tls_client_hello(uint8_t* out, const char* host, const tls_keys_t* k, const tls_session_t* s);
int tls_server_hello(const uint8_t* msg, uint32_t len, const tls_keys_t* k, server_hello_t* out);
/* The secret's length (32 or 48), or -1. */
int tls_shared_secret(const tls_keys_t* k, uint16_t group, const uint8_t* share, uint32_t len,
                      uint8_t out[48]);

/* ── certificate.c ────────────────────────────────────────────────────── */
/* Checks the chain and host name; *key is the server's public key. */
int tls_server_certificate(const uint8_t* msg, uint32_t len, int tls13, const char* host,
                           const pubkey_t** key);
uint64_t tls_certificate_end(void);     /* of the one checked last */
uint64_t tls_now(void);                 /* YYYYMMDDhhmmss */

/* ── handshake*.c ─────────────────────────────────────────────────────── */
int tls_handshake(const char* host, uint16_t port);
int tls_handshake13(const char* host, const tls_keys_t* k, const server_hello_t* sh);
int tls_handshake12(const char* host, const tls_keys_t* k, const server_hello_t* sh);

/* What one handshake needs, too much for the stack. */
struct tls_shake {
    tls_conn_t* conn;
    tls_keys_t keys;
    uint8_t hello[TLS_HELLO_MAX];
    /* message.c */
    uint8_t buf[TLS_HS_BUFFER];         /* messages being reassembled */
    uint32_t have, taken;
    sha256_t transcript;
    sha512_t transcript384;             /* for TLS 1.2 suites with SHA-384 */
    /* certificate.c */
    uint8_t cert_msg[TLS_HS_BUFFER];    /* certificates are parsed in place */
    cert_t certs[TLS_MAX_CERTS];
};

#endif
