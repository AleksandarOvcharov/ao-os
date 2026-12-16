#ifndef BIGNUM_H
#define BIGNUM_H

/* Modular arithmetic for RSA, ECDSA and X25519. Numbers are arrays of 32-bit
 * limbs (so that 32-bit hosts can test this code too), least significant first; all of them have the modulus' length. */

#include <stdint.h>
#include <stddef.h>

#define BN_MAX 128  /* 4096 bits */

typedef struct {
    int n;                  /* limbs */
    uint32_t m[BN_MAX];     /* odd modulus */
    uint32_t r2[BN_MAX];    /* R^2 mod m, R = 2^(32 n) */
    uint32_t minv;          /* -m^-1 mod 2^32 */
} mont_t;

void bn_from_bytes(uint32_t* out, int n, const uint8_t* be, size_t len);
void bn_to_bytes(const uint32_t* a, uint8_t* be, size_t len);
int  bn_cmp(const uint32_t* a, const uint32_t* b, int n);
int  bn_is_zero(const uint32_t* a, int n);

/* 0 on success; the modulus must be odd and at most 4*BN_MAX bytes. */
int  mont_init(mont_t* m, const uint8_t* be, size_t len);
void mont_mul(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b);
void mont_in(const mont_t* m, uint32_t* r, const uint32_t* a);    /* to Montgomery form */
void mont_out(const mont_t* m, uint32_t* r, const uint32_t* a);   /* back */
void mod_add(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b);
void mod_sub(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b);
/* r = a^e, a and r in Montgomery form; e big endian. */
void mont_exp(const mont_t* m, uint32_t* r, const uint32_t* a, const uint8_t* e, size_t e_len);
/* r = a^-1 for a prime modulus (Fermat), Montgomery form in and out. */
void mont_inverse(const mont_t* m, uint32_t* r, const uint32_t* a);

#endif
