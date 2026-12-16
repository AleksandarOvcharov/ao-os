/* RSA signature verification (RFC 8017): PKCS#1 v1.5 for certificates, PSS
 * for the TLS 1.3 handshake. Only public data is involved. */
#include "crypto.h"
#include "bignum.h"
#include "string.h"

/* em = sig^e mod n, as long as the modulus; returns the modulus size in bits. */
static int rsa_public(const uint8_t* n, size_t n_len, const uint8_t* e, size_t e_len,
                      const uint8_t* sig, size_t sig_len, uint8_t* em, size_t* em_len) {
    static mont_t m;
    uint32_t s[BN_MAX];
    while (n_len && *n == 0) { n++; n_len--; }
    if (n_len < 256 || mont_init(&m, n, n_len) != 0) return -1;   /* 2048 bits at least */
    if (sig_len != n_len || e_len == 0 || e_len > 8) return -1;
    bn_from_bytes(s, m.n, sig, sig_len);
    if (bn_cmp(s, m.m, m.n) >= 0) return -1;
    mont_in(&m, s, s);
    mont_exp(&m, s, s, e, e_len);
    mont_out(&m, s, s);
    bn_to_bytes(s, em, n_len);
    *em_len = n_len;
    int bits = (int)n_len * 8;
    for (uint8_t top = n[0]; !(top & 0x80); top <<= 1) bits--;
    return bits;
}

int rsa_verify_pkcs1(const uint8_t* n, size_t n_len, const uint8_t* e, size_t e_len,
                     const uint8_t* sig, size_t sig_len, hash_alg_t alg, const uint8_t* digest) {
    uint8_t em[4 * BN_MAX], want[4 * BN_MAX];
    size_t k, hlen = hash_len(alg);
    if (rsa_public(n, n_len, e, e_len, sig, sig_len, em, &k) < 0) return -1;
    /* 00 01 FF..FF 00 DigestInfo digest */
    uint8_t info[19] = {0x30, 0, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65,
                        0x03, 0x04, 0x02, 0, 0x05, 0x00, 0x04, 0};
    info[1] = (uint8_t)(17 + hlen);
    info[14] = alg == HASH_SHA256 ? 1 : alg == HASH_SHA384 ? 2 : 3;
    info[18] = (uint8_t)hlen;
    size_t pad = k - 3 - sizeof(info) - hlen;
    want[0] = 0; want[1] = 1;
    memset(want + 2, 0xff, pad);
    want[2 + pad] = 0;
    memcpy(want + 3 + pad, info, sizeof(info));
    memcpy(want + 3 + pad + sizeof(info), digest, hlen);
    return memcmp(em, want, k) == 0 ? 0 : -1;
}

int rsa_verify_pss(const uint8_t* n, size_t n_len, const uint8_t* e, size_t e_len,
                   const uint8_t* sig, size_t sig_len, hash_alg_t alg, const uint8_t* digest) {
    uint8_t full[4 * BN_MAX], db[4 * BN_MAX];
    size_t k, hlen = hash_len(alg), slen = hlen;
    int bits = rsa_public(n, n_len, e, e_len, sig, sig_len, full, &k);
    if (bits < 0) return -1;
    int em_bits = bits - 1;
    size_t em_len = (size_t)(em_bits + 7) / 8;
    const uint8_t* em = full + (k - em_len);
    if (k > em_len && full[0] != 0) return -1;
    if (em_len < hlen + slen + 2 || em[em_len - 1] != 0xbc) return -1;

    size_t db_len = em_len - hlen - 1;
    const uint8_t* h = em + db_len;
    uint8_t top_mask = (uint8_t)(0xff >> (8 * em_len - (size_t)em_bits));
    if (em[0] & ~top_mask) return -1;

    /* db = maskedDB xor MGF1(h) */
    memcpy(db, em, db_len);
    for (uint32_t counter = 0; counter * hlen < db_len; counter++) {
        uint8_t seed[HASH_MAX_LEN + 4], mask[HASH_MAX_LEN];
        memcpy(seed, h, hlen);
        for (int i = 0; i < 4; i++) seed[hlen + i] = (uint8_t)(counter >> (24 - 8 * i));
        hash(alg, seed, hlen + 4, mask);
        for (size_t i = 0; i < hlen && counter * hlen + i < db_len; i++) db[counter * hlen + i] ^= mask[i];
    }
    db[0] &= top_mask;
    size_t zeros = db_len - slen - 1;
    for (size_t i = 0; i < zeros; i++) if (db[i] != 0) return -1;
    if (db[zeros] != 1) return -1;

    uint8_t m2[8 + 2 * HASH_MAX_LEN], h2[HASH_MAX_LEN];
    memset(m2, 0, 8);
    memcpy(m2 + 8, digest, hlen);
    memcpy(m2 + 8 + hlen, db + zeros + 1, slen);
    hash(alg, m2, 8 + hlen + slen, h2);
    return memcmp(h, h2, hlen) == 0 ? 0 : -1;
}
