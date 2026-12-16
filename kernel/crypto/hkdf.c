/* HMAC-SHA256 (RFC 2104) and HKDF-Expand-Label of TLS 1.3 (RFC 8446). */
#include "crypto.h"
#include "string.h"

void hmac_sha256(const uint8_t* key, size_t key_len, const void* data, size_t len, uint8_t out[32]) {
    uint8_t k[64], pad[64], inner[32];
    sha256_t s;
    memset(k, 0, sizeof(k));
    if (key_len > 64) hash(HASH_SHA256, key, key_len, k);
    else memcpy(k, key, key_len);

    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, data, len);
    sha256_final(&s, inner);

    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha256_init(&s);
    sha256_update(&s, pad, 64);
    sha256_update(&s, inner, 32);
    sha256_final(&s, out);
}

void hkdf_expand_label(const uint8_t secret[32], const char* label,
                       const uint8_t* context, size_t context_len, uint8_t* out, size_t out_len) {
    /* One block of HKDF-Expand is enough for every TLS 1.3 SHA-256 secret. */
    uint8_t info[128], block[32];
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
