/* Arithmetic with the points of a curve. */
#include "ecc.h"

void ecc_double(const mont_t* f, point_t* r, const point_t* a) {
    if (bn_is_zero(a->z, f->n) || bn_is_zero(a->y, f->n)) { memset(r, 0, sizeof(*r)); return; }
    uint32_t delta[L], gamma[L], beta[L], alpha[L], t[L], u[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(f, delta, a->z, a->z);
    mont_mul(f, gamma, a->y, a->y);
    mont_mul(f, beta, a->x, gamma);
    mod_sub(f, t, a->x, delta);
    mod_add(f, u, a->x, delta);
    mont_mul(f, t, t, u);
    mod_add(f, alpha, t, t);
    mod_add(f, alpha, alpha, t);                   /* 3 (x - z^2)(x + z^2) */

    mod_add(f, beta, beta, beta);
    mod_add(f, beta, beta, beta);                  /* 4 beta */
    mont_mul(f, o.x, alpha, alpha);
    mod_sub(f, o.x, o.x, beta);
    mod_sub(f, o.x, o.x, beta);
    mod_add(f, o.z, a->y, a->z);
    mont_mul(f, o.z, o.z, o.z);
    mod_sub(f, o.z, o.z, gamma);
    mod_sub(f, o.z, o.z, delta);
    mod_sub(f, t, beta, o.x);
    mont_mul(f, o.y, alpha, t);
    mont_mul(f, u, gamma, gamma);
    mod_add(f, u, u, u);
    mod_add(f, u, u, u);
    mod_add(f, u, u, u);                           /* 8 gamma^2 */
    mod_sub(f, o.y, o.y, u);
    *r = o;
}

void ecc_add(const mont_t* f, point_t* r, const point_t* a, const point_t* b) {
    if (bn_is_zero(a->z, f->n)) { *r = *b; return; }
    if (bn_is_zero(b->z, f->n)) { *r = *a; return; }
    uint32_t z1[L], z2[L], u1[L], u2[L], s1[L], s2[L], h[L], rr[L], hh[L], hhh[L], v[L], t[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(f, z1, a->z, a->z);
    mont_mul(f, z2, b->z, b->z);
    mont_mul(f, u1, a->x, z2);
    mont_mul(f, u2, b->x, z1);
    mont_mul(f, t, b->z, z2);  mont_mul(f, s1, a->y, t);
    mont_mul(f, t, a->z, z1);  mont_mul(f, s2, b->y, t);
    mod_sub(f, h, u2, u1);
    mod_sub(f, rr, s2, s1);
    if (bn_is_zero(h, f->n)) {
        if (bn_is_zero(rr, f->n)) { ecc_double(f, r, a); return; }
        memset(r, 0, sizeof(*r));
        return;
    }
    mont_mul(f, hh, h, h);
    mont_mul(f, hhh, h, hh);
    mont_mul(f, v, u1, hh);
    mont_mul(f, o.x, rr, rr);
    mod_sub(f, o.x, o.x, hhh);
    mod_sub(f, o.x, o.x, v);
    mod_sub(f, o.x, o.x, v);
    mod_sub(f, t, v, o.x);
    mont_mul(f, o.y, rr, t);
    mont_mul(f, t, s1, hhh);
    mod_sub(f, o.y, o.y, t);
    mont_mul(f, t, a->z, b->z);
    mont_mul(f, o.z, t, h);
    *r = o;
}

/* r = scalar * p, always doubling and adding. */
void ecc_mul(const mont_t* f, point_t* r, const uint8_t* scalar, size_t len, const point_t* p) {
    point_t acc, sum;
    memset(&acc, 0, sizeof(acc));
    for (int i = 0; i < (int)(8 * len); i++) {
        uint32_t mask = 0u - (uint32_t)((scalar[i / 8] >> (7 - i % 8)) & 1);
        ecc_double(f, &acc, &acc);
        ecc_add(f, &sum, &acc, p);
        uint32_t* a = (uint32_t*)&acc;
        const uint32_t* b = (const uint32_t*)&sum;
        for (size_t k = 0; k < sizeof(acc) / 4; k++) a[k] ^= (a[k] ^ b[k]) & mask;
    }
    *r = acc;
}
