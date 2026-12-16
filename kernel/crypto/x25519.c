/* X25519 key exchange (RFC 7748): the Montgomery ladder. */
#include "crypto.h"
#include "bignum.h"
#include "string.h"

#define L 8

static void swap(uint32_t* a, uint32_t* b, uint32_t bit) {
    uint32_t mask = 0 - bit;
    for (int i = 0; i < L; i++) {
        uint32_t t = (a[i] ^ b[i]) & mask;
        a[i] ^= t;
        b[i] ^= t;
    }
}

static void reverse(uint8_t* out, const uint8_t* in) {
    for (int i = 0; i < 32; i++) out[i] = in[31 - i];
}

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
    static mont_t f;                     /* the field of 2^255 - 19 */
    static int ready;
    uint8_t be[32], k[32];
    if (!ready) {
        memset(be, 0xff, 32);
        be[0] = 0x7f; be[31] = 0xed;
        mont_init(&f, be, 32);
        ready = 1;
    }
    memcpy(k, scalar, 32);
    k[0] &= 248; k[31] &= 127; k[31] |= 64;

    uint32_t u[L], x1[L], x2[L], z2[L] = {0}, x3[L], z3[L], one[L] = {1}, a24[L] = {121665};
    reverse(be, point);
    be[0] &= 0x7f;
    bn_from_bytes(u, L, be, 32);
    mont_in(&f, x1, u);                  /* also reduces values >= p */
    mont_in(&f, x2, one);
    mont_in(&f, z3, one);
    memcpy(x3, x1, sizeof(x3));
    mont_in(&f, a24, a24);

    uint32_t swapped = 0;
    for (int t = 254; t >= 0; t--) {
        uint32_t bit = (uint32_t)((k[t / 8] >> (t % 8)) & 1);
        swapped ^= bit;
        swap(x2, x3, swapped);
        swap(z2, z3, swapped);
        swapped = bit;

        uint32_t a[L], aa[L], b[L], bb[L], e[L], c[L], d[L], da[L], cb[L];
        mod_add(&f, a, x2, z2);  mont_mul(&f, aa, a, a);
        mod_sub(&f, b, x2, z2);  mont_mul(&f, bb, b, b);
        mod_sub(&f, e, aa, bb);
        mod_add(&f, c, x3, z3);
        mod_sub(&f, d, x3, z3);
        mont_mul(&f, da, d, a);
        mont_mul(&f, cb, c, b);
        mod_add(&f, x3, da, cb); mont_mul(&f, x3, x3, x3);
        mod_sub(&f, z3, da, cb); mont_mul(&f, z3, z3, z3); mont_mul(&f, z3, z3, x1);
        mont_mul(&f, x2, aa, bb);
        mont_mul(&f, z2, a24, e); mod_add(&f, z2, z2, aa); mont_mul(&f, z2, z2, e);
    }
    swap(x2, x3, swapped);
    swap(z2, z3, swapped);

    mont_inverse(&f, z2, z2);
    mont_mul(&f, x2, x2, z2);
    mont_out(&f, x2, x2);
    bn_to_bytes(x2, be, 32);
    reverse(out, be);
}

void x25519_base(uint8_t out[32], const uint8_t scalar[32]) {
    static const uint8_t nine[32] = {9};
    x25519(out, scalar, nine);
}
