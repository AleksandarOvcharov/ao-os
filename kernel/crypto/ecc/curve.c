/* The two curves, and points as bytes. */
#include "ecc.h"

mont_t ecc_field;    /* field */
mont_t ecc_order;    /* group order */

static const curve_t P256 = {
    "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
    "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
    "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
    "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
    "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5"
};
static const curve_t P384 = {
    "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
    "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973",
    "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
    "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
    "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f"
};

static void unhex(const char* s, uint8_t* out, size_t len) {
    for (size_t i = 0; i < 2 * len; i++) {
        uint8_t v = (uint8_t)(s[i] <= '9' ? s[i] - '0' : s[i] - 'a' + 10);
        out[i / 2] = (uint8_t)((out[i / 2] << 4) | v);
    }
}

/* A curve ecc_constant as a number; mont selects Montgomery form. */
void ecc_constant(uint32_t* out, const char* hex, size_t len, int mont) {
    uint8_t tmp[48] = {0};
    unhex(hex, tmp, len);
    bn_from_bytes(out, ecc_field.n, tmp, len);
    if (mont) mont_in(&ecc_field, out, out);
}

void ecc_select(const curve_t* c, size_t len) {
    uint8_t tmp[48] = {0};
    unhex(c->p, tmp, len); mont_init(&ecc_field, tmp, len);
    unhex(c->n, tmp, len); mont_init(&ecc_order, tmp, len);
}

/* 0x04 || X || Y into q; -1 unless it is a point of the curve
 * (y^2 = x^3 - 3x + b). */
int ecc_load(const curve_t* c, size_t len, const uint8_t* point, point_t* q) {
    uint32_t b[L], lhs[L], rhs[L], one[L] = {1};
    int n = ecc_field.n;
    memset(q, 0, sizeof(*q));
    if (point[0] != 0x04) return -1;
    bn_from_bytes(q->x, n, point + 1, len);
    bn_from_bytes(q->y, n, point + 1 + len, len);
    if (bn_cmp(q->x, ecc_field.m, n) >= 0 || bn_cmp(q->y, ecc_field.m, n) >= 0) return -1;
    mont_in(&ecc_field, q->x, q->x);
    mont_in(&ecc_field, q->y, q->y);
    mont_in(&ecc_field, q->z, one);
    ecc_constant(b, c->b, len, 1);
    mont_mul(&ecc_field, lhs, q->y, q->y);
    mont_mul(&ecc_field, rhs, q->x, q->x);
    mont_mul(&ecc_field, rhs, rhs, q->x);
    for (int i = 0; i < 3; i++) mod_sub(&ecc_field, rhs, rhs, q->x);
    mod_add(&ecc_field, rhs, rhs, b);
    return bn_cmp(lhs, rhs, n) == 0 ? 0 : -1;
}

/* The affine coordinates of p (not infinity), big endian; y may be null. */
void ecc_affine(const point_t* p, uint8_t* x, uint8_t* y, size_t len) {
    uint32_t zinv[L], z2[L], t[L];
    mont_inverse(&ecc_field, zinv, p->z);
    mont_mul(&ecc_field, z2, zinv, zinv);
    mont_mul(&ecc_field, t, p->x, z2);
    mont_out(&ecc_field, t, t);
    bn_to_bytes(t, x, len);
    if (!y) return;
    mont_mul(&ecc_field, z2, z2, zinv);
    mont_mul(&ecc_field, t, p->y, z2);
    mont_out(&ecc_field, t, t);
    bn_to_bytes(t, y, len);
}

const curve_t* ecc_curve(int curve_bytes) {
    return curve_bytes == 32 ? &P256 : curve_bytes == 48 ? &P384 : 0;
}
