/* The TLS 1.3 key schedule (RFC 8446 section 7), SHA-256 suites only. */
#include "tls_internal.h"

static size_t key_length(uint16_t suite) { return suite == SUITE_AES128_GCM ? 16 : 32; }

void tls_set_traffic(traffic_t* t, const uint8_t secret[32], uint16_t suite) {
    memcpy(t->secret, secret, 32);
    hkdf_expand_label(secret, "key", 0, 0, t->key, key_length(suite));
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

void tls_handshake_secrets(const uint8_t shared[32], const uint8_t transcript[32],
                           uint8_t client[32], uint8_t server[32], uint8_t master[32]) {
    uint8_t zero[32] = {0}, early[32], salt[32], handshake[32];
    hmac_sha256(zero, 32, zero, 32, early);                 /* HKDF-Extract(salt, ikm) */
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
