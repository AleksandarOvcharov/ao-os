/* The rest of a TLS 1.2 handshake after ServerHello (RFC 5246): ephemeral
 * ECDH only, AEAD cipher suites only, no renegotiation, no client certificate.
 * Sessions are resumed with tickets (RFC 5077), not by their number. */
#include "tls_internal.h"

static int ecdsa_suite(uint16_t s) {
    return s == SUITE_ECDHE_ECDSA_CHACHA || s == SUITE_ECDHE_ECDSA_AES128 ||
           s == SUITE_ECDHE_ECDSA_AES256;
}

/* ServerKeyExchange: the server's ECDH key, signed together with both random
 * values. Copies the key out. */
static int key_exchange(const pubkey_t* key, const uint8_t* msg, uint32_t len,
                        const tls_keys_t* k, const server_hello_t* sh,
                        uint16_t* group, uint8_t share[TLS_POINT_MAX], uint32_t* share_len) {
    reader_t r = { msg + 4, msg + len, 0 };
    const uint8_t* params = r.p;
    uint32_t curve_type = tls_number(&r, 1);
    *group = (uint16_t)tls_number(&r, 2);
    uint32_t n = tls_number(&r, 1);
    const uint8_t* point = tls_take(&r, n);
    size_t params_len = (size_t)(r.p - params);
    uint16_t alg = (uint16_t)tls_number(&r, 2);
    uint32_t sig_len = tls_number(&r, 2);
    span_t sig = { r.p, sig_len };
    tls_take(&r, sig_len);
    if (r.bad || r.p != r.end || curve_type != 3 || n > TLS_POINT_MAX) return tls_fail("malformed ServerKeyExchange");

    uint8_t signed_data[64 + 4 + TLS_POINT_MAX];
    memcpy(signed_data, k->random, 32);
    memcpy(signed_data + 32, sh->random, 32);
    memcpy(signed_data + 64, params, params_len);
    /* The signature must be of the kind the cipher suite names. */
    if ((key->type == KEY_RSA) == ecdsa_suite(sh->suite) ||
        tls_check_signature(key, alg, signed_data, 64 + params_len, sig) != 0)
        return tls_fail("the server could not prove it owns its certificate");
    memcpy(share, point, n);
    *share_len = n;
    return 0;
}

/* The server's ChangeCipherSpec: its records are protected from here on. */
static int expect_change_cipher_spec(void) {
    uint8_t type, *data;
    uint32_t len;
    if (tls_messages_pending()) return tls_fail("data before ChangeCipherSpec");
    if (tls_record_read(tls_hs, &type, &data, &len, TLS_HS_TIMEOUT) != 1)
        return tls_fail("connection closed during the handshake");
    if (type == REC_ALERT) return tls_fail("the server refused the handshake");
    if (type != REC_CCS || len != 1 || data[0] != 1) return tls_fail("expected ChangeCipherSpec");
    tls_hs->encrypt_in = 1;
    return 0;
}

/* Our ChangeCipherSpec and Finished. */
static int send_finished(const uint8_t master[48], hash_alg_t h) {
    static const uint8_t ccs[1] = {1};
    if (tls_record_write(tls_hs, REC_CCS, ccs, sizeof(ccs))) return -1;
    tls_hs->encrypt_out = 1;

    uint8_t finished[16] = {HS_FINISHED, 0, 0, 12}, th[48];
    size_t th_len = tls12_transcript_hash(th);
    tls12_prf(h, master, 48, "client finished", th, th_len, finished + 4, 12);
    tls_transcript_add(finished, sizeof(finished));
    return tls_record_write(tls_hs, REC_HANDSHAKE, finished, sizeof(finished));
}

/* The server's, after a ticket if it has announced one. */
static int expect_finished(const uint8_t master[48], hash_alg_t h, int ticket) {
    uint8_t type, *msg, mac[12], th[48];
    uint32_t len;
    if (ticket) {
        if (tls_next_message(&type, &msg, &len)) return -1;
        if (type != HS_NEW_SESSION_TICKET) return tls_fail("expected NewSessionTicket");
        tls_transcript_add(msg, len);
        if (tls_ticket12(&tls_hs->session, msg, len)) return -1;
    }
    if (expect_change_cipher_spec()) return -1;
    size_t th_len = tls12_transcript_hash(th);
    tls12_prf(h, master, 48, "server finished", th, th_len, mac, sizeof(mac));
    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_FINISHED || len != 16 || !crypto_equal(mac, msg + 4, 12))
        return tls_fail("the handshake was tampered with");
    tls_transcript_add(msg, len);
    if (tls_messages_pending()) return tls_fail("data after Finished");
    return 0;
}

int tls_handshake12(const char* host, const tls_keys_t* k, const server_hello_t* sh) {
    uint8_t type, *msg;
    uint32_t len;
    hash_alg_t h = tls_suite_hash(sh->suite);
    uint8_t* master = tls_hs->session.secret;

    if (sh->resumed) {                               /* the server knows the master secret, or its Finished is wrong */
        tls12_set_keys(master, k->random, sh->random);
        return expect_finished(master, h, sh->ticket) || send_finished(master, h) ? -1 : 0;
    }

    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_CERTIFICATE) return tls_fail("expected Certificate");
    tls_transcript_add(msg, len);
    const pubkey_t* key;
    if (tls_server_certificate(msg, len, 0, host, &key)) return -1;

    uint16_t group = 0;
    uint8_t share[TLS_POINT_MAX];
    uint32_t share_len = 0;
    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_SERVER_KEY_EXCHANGE) return tls_fail("expected ServerKeyExchange");
    tls_transcript_add(msg, len);
    if (key_exchange(key, msg, len, k, sh, &group, share, &share_len)) return -1;

    int wants_certificate = 0;
    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type == HS_CERTIFICATE_REQUEST) {
        wants_certificate = 1;
        tls_transcript_add(msg, len);
        if (tls_next_message(&type, &msg, &len)) return -1;
    }
    if (type != HS_SERVER_HELLO_DONE || len != 4) return tls_fail("expected ServerHelloDone");
    tls_transcript_add(msg, len);
    if (tls_messages_pending()) return tls_fail("data after ServerHelloDone");

    uint8_t premaster[48];
    int secret_len = tls_shared_secret(k, group, share, share_len, premaster);
    if (secret_len < 0) return -1;

    if (wants_certificate) {                         /* answer: we have none */
        static const uint8_t none[7] = {HS_CERTIFICATE, 0, 0, 3, 0, 0, 0};
        tls_transcript_add(none, sizeof(none));
        if (tls_record_write(tls_hs, REC_HANDSHAKE, none, sizeof(none))) return -1;
    }
    uint8_t cke[4 + 1 + TLS_POINT_MAX] = {HS_CLIENT_KEY_EXCHANGE, 0, 0};
    uint32_t pub;
    if (group == GROUP_X25519) {
        pub = 32;
        memcpy(cke + 5, k->x_pub, pub);
    } else if (group == GROUP_P256) {
        pub = 65;
        memcpy(cke + 5, k->p_pub, pub);
    } else {
        pub = TLS_POINT_MAX;
        if (ecdh_public(48, cke + 5, k->q_priv)) return tls_fail("key generation failed");
    }
    cke[3] = (uint8_t)(pub + 1);
    cke[4] = (uint8_t)pub;
    tls_transcript_add(cke, 5 + pub);
    if (tls_record_write(tls_hs, REC_HANDSHAKE, cke, 5 + pub)) return -1;

    uint8_t seed[64], th[48];
    if (sh->extended_master) {                       /* RFC 7627 */
        size_t n = tls12_transcript_hash(th);
        tls12_prf(h, premaster, (size_t)secret_len, "extended master secret", th, n, master, 48);
    } else {
        memcpy(seed, k->random, 32);
        memcpy(seed + 32, sh->random, 32);
        tls12_prf(h, premaster, (size_t)secret_len, "master secret", seed, 64, master, 48);
    }
    tls12_set_keys(master, k->random, sh->random);

    memset(premaster, 0, sizeof(premaster));
    return send_finished(master, h) || expect_finished(master, h, sh->ticket) ? -1 : 0;
}
