/* ECDSA verification on the NIST curves P-256 and P-384, and ECDH on both
 * (Jacobian coordinates, a = -3). Verification only sees public data; the ECDH
 * scalar is secret but used for one connection, and every bit costs the same
 * point operations. */
#include "crypto.h"
#include "bignum.h"
#include "string.h"

#define L 12     /* limbs of P-384 */

typedef struct { uint32_t x[L], y[L], z[L]; } point_t;   /* z = 0: infinity */

typedef struct { const char* p; const char* n; const char* b; const char* gx; const char* gy; } curve_t;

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

static mont_t fp;    /* field */
static mont_t fn;    /* group order */

static void unhex(const char* s, uint8_t* out, size_t len) {
    for (size_t i = 0; i < 2 * len; i++) {
        uint8_t v = (uint8_t)(s[i] <= '9' ? s[i] - '0' : s[i] - 'a' + 10);
        out[i / 2] = (uint8_t)((out[i / 2] << 4) | v);
    }
}

/* A curve constant as a number; mont selects Montgomery form. */
static void constant(uint32_t* out, const char* hex, size_t len, int mont) {
    uint8_t tmp[48] = {0};
    unhex(hex, tmp, len);
    bn_from_bytes(out, fp.n, tmp, len);
    if (mont) mont_in(&fp, out, out);
}

/* x -= n if x >= n (x is below 2n here). */
static void reduce_order(uint32_t* x) {
    uint32_t borrow = 0;
    if (bn_cmp(x, fn.m, fn.n) < 0) return;
    for (int i = 0; i < fn.n; i++) {
        uint32_t d = x[i] - fn.m[i] - borrow;
        borrow = (x[i] < fn.m[i]) || (borrow && x[i] == fn.m[i]);
        x[i] = d;
    }
}

static void point_double(point_t* r, const point_t* a) {
    if (bn_is_zero(a->z, fp.n) || bn_is_zero(a->y, fp.n)) { memset(r, 0, sizeof(*r)); return; }
    uint32_t delta[L], gamma[L], beta[L], alpha[L], t[L], u[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(&fp, delta, a->z, a->z);
    mont_mul(&fp, gamma, a->y, a->y);
    mont_mul(&fp, beta, a->x, gamma);
    mod_sub(&fp, t, a->x, delta);
    mod_add(&fp, u, a->x, delta);
    mont_mul(&fp, t, t, u);
    mod_add(&fp, alpha, t, t);
    mod_add(&fp, alpha, alpha, t);                   /* 3 (x - z^2)(x + z^2) */

    mod_add(&fp, beta, beta, beta);
    mod_add(&fp, beta, beta, beta);                  /* 4 beta */
    mont_mul(&fp, o.x, alpha, alpha);
    mod_sub(&fp, o.x, o.x, beta);
    mod_sub(&fp, o.x, o.x, beta);
    mod_add(&fp, o.z, a->y, a->z);
    mont_mul(&fp, o.z, o.z, o.z);
    mod_sub(&fp, o.z, o.z, gamma);
    mod_sub(&fp, o.z, o.z, delta);
    mod_sub(&fp, t, beta, o.x);
    mont_mul(&fp, o.y, alpha, t);
    mont_mul(&fp, u, gamma, gamma);
    mod_add(&fp, u, u, u);
    mod_add(&fp, u, u, u);
    mod_add(&fp, u, u, u);                           /* 8 gamma^2 */
    mod_sub(&fp, o.y, o.y, u);
    *r = o;
}

static void point_add(point_t* r, const point_t* a, const point_t* b) {
    if (bn_is_zero(a->z, fp.n)) { *r = *b; return; }
    if (bn_is_zero(b->z, fp.n)) { *r = *a; return; }
    uint32_t z1[L], z2[L], u1[L], u2[L], s1[L], s2[L], h[L], rr[L], hh[L], hhh[L], v[L], t[L];
    point_t o;
    memset(&o, 0, sizeof(o));
    mont_mul(&fp, z1, a->z, a->z);
    mont_mul(&fp, z2, b->z, b->z);
    mont_mul(&fp, u1, a->x, z2);
    mont_mul(&fp, u2, b->x, z1);
    mont_mul(&fp, t, b->z, z2);  mont_mul(&fp, s1, a->y, t);
    mont_mul(&fp, t, a->z, z1);  mont_mul(&fp, s2, b->y, t);
    mod_sub(&fp, h, u2, u1);
    mod_sub(&fp, rr, s2, s1);
    if (bn_is_zero(h, fp.n)) {
        if (bn_is_zero(rr, fp.n)) { point_double(r, a); return; }
        memset(r, 0, sizeof(*r));
        return;
    }
    mont_mul(&fp, hh, h, h);
    mont_mul(&fp, hhh, h, hh);
    mont_mul(&fp, v, u1, hh);
    mont_mul(&fp, o.x, rr, rr);
    mod_sub(&fp, o.x, o.x, hhh);
    mod_sub(&fp, o.x, o.x, v);
    mod_sub(&fp, o.x, o.x, v);
    mod_sub(&fp, t, v, o.x);
    mont_mul(&fp, o.y, rr, t);
    mont_mul(&fp, t, s1, hhh);
    mod_sub(&fp, o.y, o.y, t);
    mont_mul(&fp, t, a->z, b->z);
    mont_mul(&fp, o.z, t, h);
    *r = o;
}

/* One DER INTEGER at *p, as a number in 1 .. order-1. */
static int der_int(const uint8_t** p, const uint8_t* end, uint32_t* out, size_t bytes) {
    const uint8_t* q = *p;
    if (end - q < 2 || q[0] != 0x02 || (q[1] & 0x80) || end - q - 2 < q[1]) return -1;
    size_t len = q[1];
    q += 2;
    *p = q + len;
    while (len && *q == 0) { q++; len--; }
    if (len > bytes) return -1;
    bn_from_bytes(out, fn.n, q, len);
    return bn_is_zero(out, fn.n) || bn_cmp(out, fn.m, fn.n) >= 0 ? -1 : 0;
}

static void select_curve(const curve_t* c, size_t len) {
    uint8_t tmp[48] = {0};
    unhex(c->p, tmp, len); mont_init(&fp, tmp, len);
    unhex(c->n, tmp, len); mont_init(&fn, tmp, len);
}

/* 0x04 || X || Y into q; -1 unless it is a point of the curve
 * (y^2 = x^3 - 3x + b). */
static int load_point(const curve_t* c, size_t len, const uint8_t* point, point_t* q) {
    uint32_t b[L], lhs[L], rhs[L], one[L] = {1};
    int n = fp.n;
    memset(q, 0, sizeof(*q));
    if (point[0] != 0x04) return -1;
    bn_from_bytes(q->x, n, point + 1, len);
    bn_from_bytes(q->y, n, point + 1 + len, len);
    if (bn_cmp(q->x, fp.m, n) >= 0 || bn_cmp(q->y, fp.m, n) >= 0) return -1;
    mont_in(&fp, q->x, q->x);
    mont_in(&fp, q->y, q->y);
    mont_in(&fp, q->z, one);
    constant(b, c->b, len, 1);
    mont_mul(&fp, lhs, q->y, q->y);
    mont_mul(&fp, rhs, q->x, q->x);
    mont_mul(&fp, rhs, rhs, q->x);
    for (int i = 0; i < 3; i++) mod_sub(&fp, rhs, rhs, q->x);
    mod_add(&fp, rhs, rhs, b);
    return bn_cmp(lhs, rhs, n) == 0 ? 0 : -1;
}

/* The affine coordinates of p (not infinity), big endian; y may be null. */
static void to_affine(const point_t* p, uint8_t* x, uint8_t* y, size_t len) {
    uint32_t zinv[L], z2[L], t[L];
    mont_inverse(&fp, zinv, p->z);
    mont_mul(&fp, z2, zinv, zinv);
    mont_mul(&fp, t, p->x, z2);
    mont_out(&fp, t, t);
    bn_to_bytes(t, x, len);
    if (!y) return;
    mont_mul(&fp, z2, z2, zinv);
    mont_mul(&fp, t, p->y, z2);
    mont_out(&fp, t, t);
    bn_to_bytes(t, y, len);
}

/* r = scalar * p, always doubling and adding. */
static void point_mul(point_t* r, const uint8_t* scalar, size_t len, const point_t* p) {
    point_t acc, sum;
    memset(&acc, 0, sizeof(acc));
    for (int i = 0; i < (int)(8 * len); i++) {
        uint32_t mask = 0u - (uint32_t)((scalar[i / 8] >> (7 - i % 8)) & 1);
        point_double(&acc, &acc);
        point_add(&sum, &acc, p);
        uint32_t* a = (uint32_t*)&acc;
        const uint32_t* b = (const uint32_t*)&sum;
        for (size_t k = 0; k < sizeof(acc) / 4; k++) a[k] ^= (a[k] ^ b[k]) & mask;
    }
    *r = acc;
}

static const curve_t* curve_of(int curve_bytes) {
    return curve_bytes == 32 ? &P256 : curve_bytes == 48 ? &P384 : 0;
}

int ecdh_public(int curve_bytes, uint8_t* out, const uint8_t* priv) {
    const curve_t* c = curve_of(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    select_curve(c, len);
    point_t g, r;
    uint32_t one[L] = {1};
    memset(&g, 0, sizeof(g));
    constant(g.x, c->gx, len, 1);
    constant(g.y, c->gy, len, 1);
    mont_in(&fp, g.z, one);
    point_mul(&r, priv, len, &g);
    if (bn_is_zero(r.z, fp.n)) return -1;
    out[0] = 0x04;
    to_affine(&r, out + 1, out + 1 + len, len);
    return 0;
}

int ecdh_shared(int curve_bytes, uint8_t* out, const uint8_t* priv, const uint8_t* peer, size_t peer_len) {
    const curve_t* c = curve_of(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    select_curve(c, len);
    point_t q, r;
    if (peer_len != 1 + 2 * len || load_point(c, len, peer, &q)) return -1;
    point_mul(&r, priv, len, &q);
    if (bn_is_zero(r.z, fp.n)) return -1;
    to_affine(&r, out, 0, len);
    return 0;
}

int ecdsa_verify(int curve_bytes, const uint8_t* point, size_t point_len,
                 const uint8_t* sig, size_t sig_len, const uint8_t* digest, size_t digest_len) {
    if (curve_bytes != 32 && curve_bytes != 48) return -1;
    const curve_t* c = curve_bytes == 32 ? &P256 : &P384;
    size_t len = (size_t)curve_bytes;
    if (point_len != 1 + 2 * len) return -1;

    select_curve(c, len);
    int n = fp.n;

    /* Signature: SEQUENCE { INTEGER r, INTEGER s } */
    const uint8_t* p = sig;
    const uint8_t* end = sig + sig_len;
    if (sig_len < 8 || p[0] != 0x30) return -1;
    p += (p[1] == 0x81) ? 3 : 2;
    uint32_t r[L] = {0}, s[L] = {0}, e[L] = {0};
    if (der_int(&p, end, r, len) || der_int(&p, end, s, len)) return -1;

    point_t g, q;
    uint32_t one[L] = {1};
    memset(&g, 0, sizeof(g));
    if (load_point(c, len, point, &q)) return -1;

    constant(g.x, c->gx, len, 1);
    constant(g.y, c->gy, len, 1);
    mont_in(&fp, g.z, one);

    /* u1 = digest / s, u2 = r / s (mod n). */
    bn_from_bytes(e, n, digest, digest_len < len ? digest_len : len);
    reduce_order(e);
    uint32_t w[L], u1[L], u2[L];
    mont_in(&fn, w, s);
    mont_inverse(&fn, w, w);                /* w = s^-1 in Montgomery form */
    mont_mul(&fn, u1, e, w);                /* plain * Montgomery = plain */
    mont_mul(&fn, u2, r, w);

    /* R = u1 G + u2 Q, scanning both scalars together. */
    point_t sum, acc;
    point_add(&sum, &g, &q);
    memset(&acc, 0, sizeof(acc));
    for (int i = 32 * n - 1; i >= 0; i--) {
        int b1 = (int)((u1[i / 32] >> (i % 32)) & 1), b2 = (int)((u2[i / 32] >> (i % 32)) & 1);
        point_double(&acc, &acc);
        if (b1 && b2) point_add(&acc, &acc, &sum);
        else if (b1) point_add(&acc, &acc, &g);
        else if (b2) point_add(&acc, &acc, &q);
    }
    if (bn_is_zero(acc.z, n)) return -1;

    uint32_t zinv[L], x[L];
    mont_inverse(&fp, zinv, acc.z);
    mont_mul(&fp, zinv, zinv, zinv);
    mont_mul(&fp, x, acc.x, zinv);
    mont_out(&fp, x, x);
    reduce_order(x);                        /* x mod n == r */
    return bn_cmp(x, r, n) == 0 ? 0 : -1;
}
