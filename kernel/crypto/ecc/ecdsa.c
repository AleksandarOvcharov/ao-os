/* Checking a signature: all of it is public. */
#include "ecc.h"

/* x -= n if x >= n (x is below 2n here). */
static void reduce_order(const uint32_t* order, int n, uint32_t* x) {
    uint32_t borrow = 0;
    if (bn_cmp(x, order, n) < 0) return;
    for (int i = 0; i < n; i++) {
        uint32_t d = x[i] - order[i] - borrow;
        borrow = (x[i] < order[i]) || (borrow && x[i] == order[i]);
        x[i] = d;
    }
}

/* One DER INTEGER at *p, as a number in 1 .. order-1. */
static int der_int(const mont_t* o, const uint8_t** p, const uint8_t* end, uint32_t* out, size_t bytes) {
    const uint8_t* q = *p;
    if (end - q < 2 || q[0] != 0x02 || (q[1] & 0x80) || end - q - 2 < q[1]) return -1;
    size_t len = q[1];
    q += 2;
    *p = q + len;
    while (len && *q == 0) { q++; len--; }
    if (len > bytes) return -1;
    bn_from_bytes(out, o->n, q, len);
    return bn_is_zero(out, o->n) || bn_cmp(out, o->m, o->n) >= 0 ? -1 : 0;
}

/* From the signature, SEQUENCE { INTEGER r, INTEGER s }: r, u1 = digest / s and u2 = r / s modulo the order.
 * By itself, so that its big numbers are off the stack again before the points come. */
static __attribute__((noinline)) int scalars(const curve_t* c, size_t len, const uint8_t* sig, size_t sig_len, const uint8_t* digest, size_t digest_len,
                                             uint32_t* order, uint32_t* r, uint32_t* u1, uint32_t* u2) {
    mont_t o;
    ecc_select(&o, c->n, len);
    memcpy(order, o.m, len);

    const uint8_t* p = sig;
    const uint8_t* end = sig + sig_len;
    if (sig_len < 8 || p[0] != 0x30) return -1;
    p += (p[1] == 0x81) ? 3 : 2;
    uint32_t s[L] = {0}, h[L] = {0}, w[L];
    if (der_int(&o, &p, end, r, len) || der_int(&o, &p, end, s, len)) return -1;

    bn_from_bytes(h, o.n, digest, digest_len < len ? digest_len : len);
    reduce_order(o.m, o.n, h);
    mont_in(&o, w, s);
    mont_inverse(&o, w, w);                 /* w = s^-1 in Montgomery form */
    mont_mul(&o, u1, h, w);                 /* plain * Montgomery = plain */
    mont_mul(&o, u2, r, w);
    return 0;
}

int ecdsa_verify(int curve_bytes, const uint8_t* point, size_t point_len,
                 const uint8_t* sig, size_t sig_len, const uint8_t* digest, size_t digest_len) {
    const curve_t* c = ecc_curve(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    if (point_len != 1 + 2 * len) return -1;

    mont_t field, *f = &field;
    ecc_select(f, c->p, len);
    int n = f->n;

    uint32_t order[L], r[L] = {0}, u1[L], u2[L];
    if (scalars(c, len, sig, sig_len, digest, digest_len, order, r, u1, u2)) return -1;

    point_t g, q;
    uint32_t one[L] = {1};
    memset(&g, 0, sizeof(g));
    if (ecc_load(f, c, len, point, &q)) return -1;

    ecc_constant(f, g.x, c->gx, len, 1);
    ecc_constant(f, g.y, c->gy, len, 1);
    mont_in(f, g.z, one);

    /* R = u1 G + u2 Q, scanning both scalars together. */
    point_t sum, acc;
    ecc_add(f, &sum, &g, &q);
    memset(&acc, 0, sizeof(acc));
    for (int i = 32 * n - 1; i >= 0; i--) {
        int b1 = (int)((u1[i / 32] >> (i % 32)) & 1), b2 = (int)((u2[i / 32] >> (i % 32)) & 1);
        ecc_double(f, &acc, &acc);
        if (b1 && b2) ecc_add(f, &acc, &acc, &sum);
        else if (b1) ecc_add(f, &acc, &acc, &g);
        else if (b2) ecc_add(f, &acc, &acc, &q);
    }
    if (bn_is_zero(acc.z, n)) return -1;

    uint32_t zinv[L], x[L];
    mont_inverse(f, zinv, acc.z);
    mont_mul(f, zinv, zinv, zinv);
    mont_mul(f, x, acc.x, zinv);
    mont_out(f, x, x);
    reduce_order(order, n, x);              /* x mod n == r */
    return bn_cmp(x, r, n) == 0 ? 0 : -1;
}
