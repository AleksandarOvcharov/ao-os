/* Arithmetic with the points of a curve. */
#include "ecc.h"

void ecc_double(point_t* r, const point_t* a) {
    if (bn_is_zero(a->z, ecc_field.n) || bn_is_zero(a->y, ecc_field.n)) { memset(r, 0, sizeof(*r)); return; }
    uint32_t delta[L], gamma[L], beta[L], alpha[L], t[L], u[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(&ecc_field, delta, a->z, a->z);
    mont_mul(&ecc_field, gamma, a->y, a->y);
    mont_mul(&ecc_field, beta, a->x, gamma);
    mod_sub(&ecc_field, t, a->x, delta);
    mod_add(&ecc_field, u, a->x, delta);
    mont_mul(&ecc_field, t, t, u);
    mod_add(&ecc_field, alpha, t, t);
    mod_add(&ecc_field, alpha, alpha, t);                   /* 3 (x - z^2)(x + z^2) */

    mod_add(&ecc_field, beta, beta, beta);
    mod_add(&ecc_field, beta, beta, beta);                  /* 4 beta */
    mont_mul(&ecc_field, o.x, alpha, alpha);
    mod_sub(&ecc_field, o.x, o.x, beta);
    mod_sub(&ecc_field, o.x, o.x, beta);
    mod_add(&ecc_field, o.z, a->y, a->z);
    mont_mul(&ecc_field, o.z, o.z, o.z);
    mod_sub(&ecc_field, o.z, o.z, gamma);
    mod_sub(&ecc_field, o.z, o.z, delta);
    mod_sub(&ecc_field, t, beta, o.x);
    mont_mul(&ecc_field, o.y, alpha, t);
    mont_mul(&ecc_field, u, gamma, gamma);
    mod_add(&ecc_field, u, u, u);
    mod_add(&ecc_field, u, u, u);
    mod_add(&ecc_field, u, u, u);                           /* 8 gamma^2 */
    mod_sub(&ecc_field, o.y, o.y, u);
    *r = o;
}

void ecc_add(point_t* r, const point_t* a, const point_t* b) {
    if (bn_is_zero(a->z, ecc_field.n)) { *r = *b; return; }
    if (bn_is_zero(b->z, ecc_field.n)) { *r = *a; return; }
    uint32_t z1[L], z2[L], u1[L], u2[L], s1[L], s2[L], h[L], rr[L], hh[L], hhh[L], v[L], t[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(&ecc_field, z1, a->z, a->z);
    mont_mul(&ecc_field, z2, b->z, b->z);
    mont_mul(&ecc_field, u1, a->x, z2);
    mont_mul(&ecc_field, u2, b->x, z1);
    mont_mul(&ecc_field, t, b->z, z2);  mont_mul(&ecc_field, s1, a->y, t);
    mont_mul(&ecc_field, t, a->z, z1);  mont_mul(&ecc_field, s2, b->y, t);
    mod_sub(&ecc_field, h, u2, u1);
    mod_sub(&ecc_field, rr, s2, s1);
    if (bn_is_zero(h, ecc_field.n)) {
        if (bn_is_zero(rr, ecc_field.n)) { ecc_double(r, a); return; }
        memset(r, 0, sizeof(*r));
        return;
    }
    mont_mul(&ecc_field, hh, h, h);
    mont_mul(&ecc_field, hhh, h, hh);
    mont_mul(&ecc_field, v, u1, hh);
    mont_mul(&ecc_field, o.x, rr, rr);
    mod_sub(&ecc_field, o.x, o.x, hhh);
    mod_sub(&ecc_field, o.x, o.x, v);
    mod_sub(&ecc_field, o.x, o.x, v);
    mod_sub(&ecc_field, t, v, o.x);
    mont_mul(&ecc_field, o.y, rr, t);
    mont_mul(&ecc_field, t, s1, hhh);
    mod_sub(&ecc_field, o.y, o.y, t);
    mont_mul(&ecc_field, t, a->z, b->z);
    mont_mul(&ecc_field, o.z, t, h);
    *r = o;
}

/* r = scalar * p, always doubling and adding. */
void ecc_mul(point_t* r, const uint8_t* scalar, size_t len, const point_t* p) {
    point_t acc, sum;
    memset(&acc, 0, sizeof(acc));
    for (int i = 0; i < (int)(8 * len); i++) {
        uint32_t mask = 0u - (uint32_t)((scalar[i / 8] >> (7 - i % 8)) & 1);
        ecc_double(&acc, &acc);
        ecc_add(&sum, &acc, p);
        uint32_t* a = (uint32_t*)&acc;
        const uint32_t* b = (const uint32_t*)&sum;
        for (size_t k = 0; k < sizeof(acc) / 4; k++) a[k] ^= (a[k] ^ b[k]) & mask;
    }
    *r = acc;
}
