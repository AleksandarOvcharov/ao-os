/* A shared secret. The scalar is secret but used for one connection, and every bit costs the same point operations. */
#include "ecc.h"

int ecdh_public(int curve_bytes, uint8_t* out, const uint8_t* priv) {
    const curve_t* c = ecc_curve(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    mont_t field, *f = &field;
    ecc_select(f, c->p, len);
    point_t g, r;
    uint32_t one[L] = {1};
    memset(&g, 0, sizeof(g));
    ecc_constant(f, g.x, c->gx, len, 1);
    ecc_constant(f, g.y, c->gy, len, 1);
    mont_in(f, g.z, one);
    ecc_mul(f, &r, priv, len, &g);
    if (bn_is_zero(r.z, f->n)) return -1;
    out[0] = 0x04;
    ecc_affine(f, &r, out + 1, out + 1 + len, len);
    return 0;
}

int ecdh_shared(int curve_bytes, uint8_t* out, const uint8_t* priv, const uint8_t* peer, size_t peer_len) {
    const curve_t* c = ecc_curve(curve_bytes);
    if (!c) return -1;
    size_t len = (size_t)curve_bytes;
    mont_t field, *f = &field;
    ecc_select(f, c->p, len);
    point_t q, r;
    if (peer_len != 1 + 2 * len || ecc_load(f, c, len, peer, &q)) return -1;
    ecc_mul(f, &r, priv, len, &q);
    if (bn_is_zero(r.z, f->n)) return -1;
    ecc_affine(f, &r, out, 0, len);
    return 0;
}
