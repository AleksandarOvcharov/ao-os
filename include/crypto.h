#ifndef CRYPTO_H
#define CRYPTO_H

/* The primitives behind TLS (kernel/crypto/). */

#include <stdint.h>
#include <stddef.h>

/* ── Hashes (sha256.c, sha512.c, hash.c) ──────────────────────────────── */
typedef enum { HASH_SHA256, HASH_SHA384, HASH_SHA512 } hash_alg_t;
#define HASH_MAX_LEN 64

typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; } sha256_t;
typedef struct { uint64_t h[8]; uint64_t len; uint8_t buf[128]; } sha512_t;

void sha256_init(sha256_t* s);
void sha256_update(sha256_t* s, const void* data, size_t len);
void sha256_final(sha256_t* s, uint8_t out[32]);
void sha512_init(sha512_t* s, int is384);
void sha512_update(sha512_t* s, const void* data, size_t len);
void sha512_final(sha512_t* s, uint8_t* out, int is384);
size_t hash_len(hash_alg_t alg);
void hash(hash_alg_t alg, const void* data, size_t len, uint8_t* out);
int  crypto_equal(const uint8_t* a, const uint8_t* b, size_t n);   /* constant time */

/* ── HMAC / HKDF (hkdf.c) ────────────────────────────────── */
void hmac_sha256(const uint8_t* key, size_t key_len, const void* data, size_t len, uint8_t out[32]);
/* alg is HASH_SHA256 or HASH_SHA384. */
void hmac(hash_alg_t alg, const uint8_t* key, size_t key_len, const void* data, size_t len,
          uint8_t* out);
/* The TLS 1.2 PRF (RFC 5246 5); label + seed <= 96 bytes. */
void tls12_prf(hash_alg_t alg, const uint8_t* secret, size_t secret_len, const char* label,
               const uint8_t* seed, size_t seed_len, uint8_t* out, size_t out_len);
/* HKDF-Expand-Label of TLS 1.3 (RFC 8446 7.1); out_len <= 32. */
void hkdf_expand_label(const uint8_t secret[32], const char* label,
                       const uint8_t* context, size_t context_len, uint8_t* out, size_t out_len);

/* ── AEAD: ChaCha20-Poly1305 (chacha.c, poly1305.c), AES-GCM (aes.c) ──
 * Both encrypt data in place and produce / check a 16 byte tag. The open
 * functions return 0, or -1 (data untouched) if the tag is wrong. */
void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t* data, size_t len);
void chacha_poly_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                      uint8_t* data, size_t len, uint8_t tag[16]);
int  chacha_poly_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                      uint8_t* data, size_t len, const uint8_t tag[16]);
/* key_len is 16 or 32. */
void aes_gcm_seal(const uint8_t* key, size_t key_len, const uint8_t nonce[12], const uint8_t* aad,
                  size_t aad_len, uint8_t* data, size_t len, uint8_t tag[16]);
int  aes_gcm_open(const uint8_t* key, size_t key_len, const uint8_t nonce[12], const uint8_t* aad,
                  size_t aad_len, uint8_t* data, size_t len, const uint8_t tag[16]);

/* ── Public key (bignum.c, x25519.c, rsa.c, ecdsa.c) ──────────────────── */
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
void x25519_base(uint8_t out[32], const uint8_t scalar[32]);

/* ECDH on P-256 (curve_bytes 32) and P-384 (48). The private key has
 * curve_bytes bytes, a public key is 0x04 || X || Y, the shared secret is X.
 * 0 on success; a peer point that is not on the curve is refused. */
int ecdh_public(int curve_bytes, uint8_t* out, const uint8_t* priv);
int ecdh_shared(int curve_bytes, uint8_t* out, const uint8_t* priv, const uint8_t* peer, size_t peer_len);

/* Signature checks: 0 = valid. Numbers are big endian. */
int rsa_verify_pkcs1(const uint8_t* n, size_t n_len, const uint8_t* e, size_t e_len,
                     const uint8_t* sig, size_t sig_len, hash_alg_t alg, const uint8_t* digest);
int rsa_verify_pss(const uint8_t* n, size_t n_len, const uint8_t* e, size_t e_len,
                   const uint8_t* sig, size_t sig_len, hash_alg_t alg, const uint8_t* digest);
/* point: 0x04 || X || Y; sig: DER SEQUENCE { r, s }; curve_bytes 32 or 48. */
int ecdsa_verify(int curve_bytes, const uint8_t* point, size_t point_len,
                 const uint8_t* sig, size_t sig_len, const uint8_t* digest, size_t digest_len);

/* ── Random bytes (random.c, entropy.c) ───────────────────────────────── */
/* Seeds the generator; called once at boot (it takes a moment). */
int random_init(void);
/* 0, or -1 (and zeros) if there is no trustworthy source of randomness. */
int random_bytes(void* out, size_t len);

#endif
