/* HMAC (RFC 2104), HKDF-Expand-Label of TLS 1.3 (RFC 8446) and the
 * PRF of TLS 1.2 (RFC 5246). */
#include "crypto.h"
#include "string.h"

static void digest_two(hash_alg_t alg, const uint8_t* first, size_t n,
                       const void* second, size_t m, uint8_t* out) {
    if (alg == HASH_SHA256) {
        sha256_t s;
        sha256_init(&s);
        sha256_update(&s, first, n);
        sha256_update(&s, second, m);
        sha256_final(&s, out);
    } else {
        sha512_t s;
        sha512_init(&s, 1);
        sha512_update(&s, first, n);
        sha512_update(&s, second, m);
        sha512_final(&s, out, 1);
    }
}

void hmac(hash_alg_t alg, const uint8_t* key, size_t key_len, const void* data, size_t len,
          uint8_t* out) {
    size_t block = alg == HASH_SHA256 ? 64 : 128;
    uint8_t k[128], pad[128], inner[48];
    memset(k, 0, sizeof(k));
    if (key_len > block) hash(alg, key, key_len, k);
    else memcpy(k, key, key_len);

    for (size_t i = 0; i < block; i++) pad[i] = k[i] ^ 0x36;
    digest_two(alg, pad, block, data, len, inner);
    for (size_t i = 0; i < block; i++) pad[i] = k[i] ^ 0x5c;
    digest_two(alg, pad, block, inner, hash_len(alg), out);
}

void hmac_sha256(const uint8_t* key, size_t key_len, const void* data, size_t len, uint8_t out[32]) {
    hmac(HASH_SHA256, key, key_len, data, len, out);
}

void hkdf_expand_label(const uint8_t secret[32], const char* label,
                       const uint8_t* context, size_t context_len, uint8_t* out, size_t out_len) {
    /* One block of HKDF-Expand is enough for every TLS 1.3 SHA-256 secret. */
    uint8_t info[300], block[32];       /* the context can be a ticket's nonce of 255 bytes */
    size_t llen = strlen(label), n = 0;
    info[n++] = 0;
    info[n++] = (uint8_t)out_len;
    info[n++] = (uint8_t)(6 + llen);
    memcpy(info + n, "tls13 ", 6); n += 6;
    memcpy(info + n, label, llen); n += llen;
    info[n++] = (uint8_t)context_len;
    if (context_len) memcpy(info + n, context, context_len);
    n += context_len;
    info[n++] = 1;                       /* HKDF block counter */
    hmac_sha256(secret, 32, info, n, block);
    memcpy(out, block, out_len);
}

void tls12_prf(hash_alg_t alg, const uint8_t* secret, size_t secret_len, const char* label,
               const uint8_t* seed, size_t seed_len, uint8_t* out, size_t out_len) {
    /* block = A(i) || label || seed, where A(0) = label || seed. */
    uint8_t block[48 + 96], a[48], piece[48];
    size_t h = hash_len(alg), llen = strlen(label), n = llen + seed_len;
    if (n > 96) return;
    memcpy(block + h, label, llen);
    memcpy(block + h + llen, seed, seed_len);
    hmac(alg, secret, secret_len, block + h, n, a);
    while (out_len) {
        memcpy(block, a, h);
        hmac(alg, secret, secret_len, block, h + n, piece);
        size_t take = out_len < h ? out_len : h;
        memcpy(out, piece, take);
        out += take;
        out_len -= take;
        hmac(alg, secret, secret_len, a, h, a);
    }
}
