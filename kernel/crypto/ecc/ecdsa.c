/* Checking a signature: all of it is public. */
#include "ecc.h"

/* x -= n if x >= n (x is below 2n here). */
static void reduce_order(uint32_t* x) {
    uint32_t borrow = 0;
    if (bn_cmp(x, ecc_order.m, ecc_order.n) < 0) return;
    for (int i = 0; i < ecc_order.n; i++) {
        uint32_t d = x[i] - ecc_order.m[i] - borrow;
        borrow = (x[i] < ecc_order.m[i]) || (borrow && x[i] == ecc_order.m[i]);
        x[i] = d;
    }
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
    bn_from_bytes(out, ecc_order.n, q, len);
    return bn_is_zero(out, ecc_order.n) || bn_cmp(out, ecc_order.m, ecc_order.n) >= 0 ? -1 : 0;
}

int ecdsa_verify(int curve_bytes, const uint8_t* point, size_t point_len,
                 const uint8_t* sig, size_t sig_len, const uint8_t* digest, size_t digest_len) {
    const curve_t* c = ecc_curve(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    if (point_len != 1 + 2 * len) return -1;

    ecc_select(c, len);
    int n = ecc_field.n;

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
    if (ecc_load(c, len, point, &q)) return -1;

    ecc_constant(g.x, c->gx, len, 1);
    ecc_constant(g.y, c->gy, len, 1);
    mont_in(&ecc_field, g.z, one);

    /* u1 = digest / s, u2 = r / s (mod n). */
    bn_from_bytes(e, n, digest, digest_len < len ? digest_len : len);
    reduce_order(e);
    uint32_t w[L], u1[L], u2[L];
    mont_in(&ecc_order, w, s);
    mont_inverse(&ecc_order, w, w);                /* w = s^-1 in Montgomery form */
    mont_mul(&ecc_order, u1, e, w);                /* plain * Montgomery = plain */
    mont_mul(&ecc_order, u2, r, w);

    /* R = u1 G + u2 Q, scanning both scalars together. */
    point_t sum, acc;
    ecc_add(&sum, &g, &q);
    memset(&acc, 0, sizeof(acc));
    for (int i = 32 * n - 1; i >= 0; i--) {
        int b1 = (int)((u1[i / 32] >> (i % 32)) & 1), b2 = (int)((u2[i / 32] >> (i % 32)) & 1);
        ecc_double(&acc, &acc);
        if (b1 && b2) ecc_add(&acc, &acc, &sum);
        else if (b1) ecc_add(&acc, &acc, &g);
        else if (b2) ecc_add(&acc, &acc, &q);
    }
    if (bn_is_zero(acc.z, n)) return -1;

    uint32_t zinv[L], x[L];
    mont_inverse(&ecc_field, zinv, acc.z);
    mont_mul(&ecc_field, zinv, zinv, zinv);
    mont_mul(&ecc_field, x, acc.x, zinv);
    mont_out(&ecc_field, x, x);
    reduce_order(x);                        /* x mod n == r */
    return bn_cmp(x, r, n) == 0 ? 0 : -1;
}
