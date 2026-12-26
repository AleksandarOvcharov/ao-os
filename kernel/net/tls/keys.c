/* Key derivation: the TLS 1.3 schedule (RFC 8446 section 7) and the TLS 1.2
 * key block (RFC 5246 6.3). The 1.3 suites here use SHA-256. */
#include "tls_internal.h"

void tls_set_traffic(traffic_t* t, const uint8_t secret[32], uint16_t suite) {
    memcpy(t->secret, secret, 32);
    hkdf_expand_label(secret, "key", 0, 0, t->key, tls_key_length(suite));
    hkdf_expand_label(secret, "iv", 0, 0, t->iv, 12);
    t->seq = 0;
}

void tls_update_traffic(traffic_t* t, uint16_t suite) {
    uint8_t next[32];
    hkdf_expand_label(t->secret, "traffic upd", 0, 0, next, 32);
    tls_set_traffic(t, next, suite);
}

/* Derive-Secret(secret, "derived", "") */
static void derived(const uint8_t secret[32], uint8_t out[32]) {
    uint8_t empty[32];
    hash(HASH_SHA256, "", 0, empty);
    hkdf_expand_label(secret, "derived", empty, 32, out, 32);
}

void tls_handshake_secrets(const uint8_t psk[32], const uint8_t shared[32], const uint8_t transcript[32],
                           uint8_t client[32], uint8_t server[32], uint8_t master[32]) {
    uint8_t zero[32] = {0}, early[32], salt[32], handshake[32];
    hmac_sha256(zero, 32, psk, 32, early);                 /* HKDF-Extract(salt, ikm) */
    derived(early, salt);
    hmac_sha256(salt, 32, shared, 32, handshake);
    hkdf_expand_label(handshake, "c hs traffic", transcript, 32, client, 32);
    hkdf_expand_label(handshake, "s hs traffic", transcript, 32, server, 32);
    derived(handshake, salt);
    hmac_sha256(salt, 32, zero, 32, master);
}

void tls_application_secrets(const uint8_t master[32], const uint8_t transcript[32],
                             uint8_t client[32], uint8_t server[32]) {
    hkdf_expand_label(master, "c ap traffic", transcript, 32, client, 32);
    hkdf_expand_label(master, "s ap traffic", transcript, 32, server, 32);
}

void tls_finished_mac(const uint8_t secret[32], const uint8_t transcript[32], uint8_t out[32]) {
    uint8_t key[32];
    hkdf_expand_label(secret, "finished", 0, 0, key, 32);
    hmac_sha256(key, 32, transcript, 32, out);
}

void tls_resumption_secret(const uint8_t master[32], const uint8_t transcript[32], uint8_t out[32]) {
    hkdf_expand_label(master, "res master", transcript, 32, out, 32);
}

void tls_resumption_psk(const uint8_t secret[32], const uint8_t* nonce, size_t nonce_len, uint8_t out[32]) {
    hkdf_expand_label(secret, "resumption", nonce, nonce_len, out, 32);
}

void tls_psk_binder(const uint8_t psk[32], const uint8_t transcript[32], uint8_t out[32]) {
    uint8_t zero[32] = {0}, early[32], empty[32], key[32];
    hmac_sha256(zero, 32, psk, 32, early);
    hash(HASH_SHA256, "", 0, empty);
    hkdf_expand_label(early, "res binder", empty, 32, key, 32);
    tls_finished_mac(key, transcript, out);
}

void tls12_set_keys(const uint8_t master[48], const uint8_t client_random[32],
                    const uint8_t server_random[32]) {
    size_t key = tls_key_length(tls_hs->suite);
    size_t iv = tls_suite_is_gcm(tls_hs->suite) ? 4 : 12;     /* GCM: the salt only */
    uint8_t seed[64], block[2 * (32 + 12)];         /* two keys, two IVs */
    memcpy(seed, server_random, 32);
    memcpy(seed + 32, client_random, 32);
    tls12_prf(tls_suite_hash(tls_hs->suite), master, 48, "key expansion", seed, 64, block, 2 * (key + iv));
    memcpy(tls_hs->out.key, block, key);
    memcpy(tls_hs->in.key, block + key, key);
    memcpy(tls_hs->out.iv, block + 2 * key, iv);
    memcpy(tls_hs->in.iv, block + 2 * key + iv, iv);
    tls_hs->out.seq = tls_hs->in.seq = 0;
    memset(block, 0, sizeof(block));
}
