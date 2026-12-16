/* Montgomery arithmetic. mont_mul, mod_add and mod_sub run in time that does
 * not depend on the values, which X25519 relies on. */
#include "bignum.h"
#include "string.h"

void bn_from_bytes(uint32_t* out, int n, const uint8_t* be, size_t len) {
    memset(out, 0, (size_t)n * 4);
    for (size_t i = 0; i < len && i < (size_t)n * 4; i++)
        out[i / 4] |= (uint32_t)be[len - 1 - i] << (8 * (i % 4));
}

void bn_to_bytes(const uint32_t* a, uint8_t* be, size_t len) {
    for (size_t i = 0; i < len; i++) be[len - 1 - i] = (uint8_t)(a[i / 4] >> (8 * (i % 4)));
}

int bn_cmp(const uint32_t* a, const uint32_t* b, int n) {
    for (int i = n - 1; i >= 0; i--)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

int bn_is_zero(const uint32_t* a, int n) {
    uint32_t any = 0;
    for (int i = 0; i < n; i++) any |= a[i];
    return any == 0;
}

static uint32_t add(uint32_t* r, const uint32_t* a, const uint32_t* b, int n) {
    uint64_t c = 0;
    for (int i = 0; i < n; i++) { c += (uint64_t)a[i] + b[i]; r[i] = (uint32_t)c; c >>= 32; }
    return (uint32_t)c;
}

static uint32_t sub(uint32_t* r, const uint32_t* a, const uint32_t* b, int n) {
    uint32_t borrow = 0;
    for (int i = 0; i < n; i++) {
        uint64_t d = (uint64_t)a[i] - b[i] - borrow;
        r[i] = (uint32_t)d;
        borrow = (uint32_t)(d >> 32) & 1;
    }
    return borrow;
}

/* r = (top:t) reduced once by m, without branching on the values. */
static void reduce_once(const mont_t* m, uint32_t* r, const uint32_t* t, uint32_t top) {
    uint32_t less[BN_MAX];
    uint32_t borrow = sub(less, t, m->m, m->n);
    uint32_t use_less = 0 - (uint32_t)((top != 0) | (borrow == 0));
    for (int i = 0; i < m->n; i++) r[i] = (less[i] & use_less) | (t[i] & ~use_less);
}

void mod_add(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b) {
    uint32_t t[BN_MAX];
    uint32_t top = add(t, a, b, m->n);
    reduce_once(m, r, t, top);
}

void mod_sub(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b) {
    uint32_t t[BN_MAX], wrapped[BN_MAX];
    uint32_t borrow = sub(t, a, b, m->n);
    add(wrapped, t, m->m, m->n);
    uint32_t mask = 0 - borrow;
    for (int i = 0; i < m->n; i++) r[i] = (wrapped[i] & mask) | (t[i] & ~mask);
}

void mont_mul(const mont_t* m, uint32_t* r, const uint32_t* a, const uint32_t* b) {
    int n = m->n;
    uint32_t t[BN_MAX + 2];
    memset(t, 0, (size_t)(n + 2) * 4);
    for (int i = 0; i < n; i++) {
        uint64_t c = 0;
        for (int j = 0; j < n; j++) {
            c += (uint64_t)a[j] * b[i] + t[j];
            t[j] = (uint32_t)c;
            c >>= 32;
        }
        c += t[n];
        t[n] = (uint32_t)c;
        t[n + 1] = (uint32_t)(c >> 32);

        uint32_t q = t[0] * m->minv;
        c = (uint64_t)q * m->m[0] + t[0];
        c >>= 32;
        for (int j = 1; j < n; j++) {
            c += (uint64_t)q * m->m[j] + t[j];
            t[j - 1] = (uint32_t)c;
            c >>= 32;
        }
        c += t[n];
        t[n - 1] = (uint32_t)c;
        t[n] = t[n + 1] + (uint32_t)(c >> 32);
    }
    reduce_once(m, r, t, t[n]);
}

int mont_init(mont_t* m, const uint8_t* be, size_t len) {
    while (len && *be == 0) { be++; len--; }
    if (len == 0 || len > 4 * BN_MAX || !(be[len - 1] & 1)) return -1;
    m->n = (int)((len + 3) / 4);
    bn_from_bytes(m->m, m->n, be, len);

    uint32_t inv = m->m[0];                   /* Newton: doubles the good bits */
    for (int i = 0; i < 4; i++) inv *= 2 - m->m[0] * inv;
    m->minv = 0 - inv;

    memset(m->r2, 0, sizeof(m->r2));
    m->r2[0] = 1;
    for (int i = 0; i < 64 * m->n; i++) mod_add(m, m->r2, m->r2, m->r2);
    return 0;
}

void mont_in(const mont_t* m, uint32_t* r, const uint32_t* a) { mont_mul(m, r, a, m->r2); }

void mont_out(const mont_t* m, uint32_t* r, const uint32_t* a) {
    uint32_t one[BN_MAX] = {1};
    mont_mul(m, r, a, one);
}

void mont_exp(const mont_t* m, uint32_t* r, const uint32_t* a, const uint8_t* e, size_t e_len) {
    uint32_t acc[BN_MAX], base[BN_MAX], one[BN_MAX] = {1};
    memcpy(base, a, (size_t)m->n * 4);
    mont_in(m, acc, one);
    for (size_t i = 0; i < e_len; i++)
        for (int bit = 7; bit >= 0; bit--) {
            mont_mul(m, acc, acc, acc);
            if ((e[i] >> bit) & 1) mont_mul(m, acc, acc, base);
        }
    memcpy(r, acc, (size_t)m->n * 4);
}

void mont_inverse(const mont_t* m, uint32_t* r, const uint32_t* a) {
    uint32_t exp[BN_MAX], two[BN_MAX] = {2};
    uint8_t e[4 * BN_MAX];
    sub(exp, m->m, two, m->n);
    bn_to_bytes(exp, e, (size_t)m->n * 4);
    mont_exp(m, r, a, e, (size_t)m->n * 4);
}
