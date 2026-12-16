/* One-shot hashing by algorithm, and constant-time comparison. */
#include "crypto.h"

size_t hash_len(hash_alg_t alg) {
    return alg == HASH_SHA256 ? 32 : alg == HASH_SHA384 ? 48 : 64;
}

void hash(hash_alg_t alg, const void* data, size_t len, uint8_t* out) {
    if (alg == HASH_SHA256) {
        sha256_t s;
        sha256_init(&s);
        sha256_update(&s, data, len);
        sha256_final(&s, out);
    } else {
        sha512_t s;
        sha512_init(&s, alg == HASH_SHA384);
        sha512_update(&s, data, len);
        sha512_final(&s, out, alg == HASH_SHA384);
    }
}

int crypto_equal(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t diff = 0;
    for (size_t i = 0; i < n; i++) diff |= a[i] ^ b[i];
    return diff == 0;
}
