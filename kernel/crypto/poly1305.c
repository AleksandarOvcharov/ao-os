/* Poly1305 (26-bit limbs) and the ChaCha20-Poly1305 AEAD of RFC 8439. */
#include "crypto.h"
#include "string.h"

typedef struct { uint32_t r[5], h[5], s[4]; } poly_t;

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void poly_init(poly_t* p, const uint8_t key[32]) {
    p->r[0] = le32(key) & 0x3ffffff;
    p->r[1] = (le32(key + 3) >> 2) & 0x3ffff03;
    p->r[2] = (le32(key + 6) >> 4) & 0x3ffc0ff;
    p->r[3] = (le32(key + 9) >> 6) & 0x3f03fff;
    p->r[4] = (le32(key + 12) >> 8) & 0x00fffff;
    for (int i = 0; i < 5; i++) p->h[i] = 0;
    for (int i = 0; i < 4; i++) p->s[i] = le32(key + 16 + 4 * i);
}

static void poly_block(poly_t* p, const uint8_t m[16]) {
    uint32_t* h = p->h;
    const uint32_t* r = p->r;
    h[0] += le32(m) & 0x3ffffff;
    h[1] += (le32(m + 3) >> 2) & 0x3ffffff;
    h[2] += (le32(m + 6) >> 4) & 0x3ffffff;
    h[3] += (le32(m + 9) >> 6) & 0x3ffffff;
    h[4] += (le32(m + 12) >> 8) | (1u << 24);
    uint64_t d[5], carry = 0;
    for (int i = 0; i < 5; i++) {
        d[i] = 0;
        for (int j = 0; j < 5; j++)
            d[i] += (uint64_t)h[j] * (j <= i ? r[i - j] : 5 * r[i - j + 5]);
    }
    for (int i = 0; i < 5; i++) {
        d[i] += carry;
        carry = d[i] >> 26;
        h[i] = (uint32_t)d[i] & 0x3ffffff;
    }
    h[0] += (uint32_t)carry * 5;
    h[1] += h[0] >> 26;
    h[0] &= 0x3ffffff;
}

/* Data padded with zeros to a multiple of 16, as the AEAD wants it. */
static void poly_padded(poly_t* p, const uint8_t* data, size_t len) {
    for (; len >= 16; data += 16, len -= 16) poly_block(p, data);
    if (len) {
        uint8_t last[16] = {0};
        memcpy(last, data, len);
        poly_block(p, last);
    }
}

static void poly_finish(poly_t* p, uint8_t tag[16]) {
    uint32_t* h = p->h;
    uint32_t c = 0, g[5];
    for (int i = 1; i < 5; i++) { h[i] += c; c = h[i] >> 26; h[i] &= 0x3ffffff; }
    h[0] += c * 5; c = h[0] >> 26; h[0] &= 0x3ffffff; h[1] += c;
    c = 5;                                        /* g = h - (2^130 - 5) */
    for (int i = 0; i < 5; i++) { g[i] = h[i] + c; c = g[i] >> 26; g[i] &= 0x3ffffff; }
    uint32_t mask = 0u - c;                       /* all ones if h >= p */
    for (int i = 0; i < 5; i++) h[i] = (h[i] & ~mask) | (g[i] & mask);

    uint32_t w[4] = {
        h[0] | (h[1] << 26), (h[1] >> 6) | (h[2] << 20),
        (h[2] >> 12) | (h[3] << 14), (h[3] >> 18) | (h[4] << 8)
    };
    uint64_t f = 0;
    for (int i = 0; i < 4; i++) {
        f += (uint64_t)w[i] + p->s[i];
        for (int j = 0; j < 4; j++) tag[4 * i + j] = (uint8_t)(f >> (8 * j));
        f >>= 32;
    }
}

static void aead_tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                     const uint8_t* data, size_t len, uint8_t tag[16]) {
    uint8_t otk[32] = {0}, lengths[16];
    poly_t p;
    chacha20_xor(key, nonce, 0, otk, sizeof(otk));
    poly_init(&p, otk);
    poly_padded(&p, aad, aad_len);
    poly_padded(&p, data, len);
    for (int i = 0; i < 8; i++) {
        lengths[i] = (uint8_t)((uint64_t)aad_len >> (8 * i));
        lengths[8 + i] = (uint8_t)((uint64_t)len >> (8 * i));
    }
    poly_block(&p, lengths);
    poly_finish(&p, tag);
}

void chacha_poly_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                      uint8_t* data, size_t len, uint8_t tag[16]) {
    chacha20_xor(key, nonce, 1, data, len);
    aead_tag(key, nonce, aad, aad_len, data, len, tag);
}

int chacha_poly_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                     uint8_t* data, size_t len, const uint8_t tag[16]) {
    uint8_t want[16];
    aead_tag(key, nonce, aad, aad_len, data, len, want);
    if (!crypto_equal(want, tag, 16)) return -1;
    chacha20_xor(key, nonce, 1, data, len);
    return 0;
}
