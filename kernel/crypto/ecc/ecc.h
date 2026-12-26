#ifndef ECC_H
#define ECC_H

/* The NIST curves P-256 and P-384 (Jacobian coordinates, a = -3). */

#include "crypto.h"
#include "../bignum.h"
#include "string.h"

#define L 12     /* limbs of P-384 */

typedef struct { uint32_t x[L], y[L], z[L]; } point_t;   /* z = 0: infinity */

typedef struct { const char* p; const char* n; const char* b; const char* gx; const char* gy; } curve_t;

/* curve.c */
const curve_t* ecc_curve(int curve_bytes);              /* 32 or 48; else 0 */
void ecc_select(mont_t* m, const char* hex, size_t len);     /* to calculate modulo one of its numbers; f below: p */
void ecc_constant(const mont_t* f, uint32_t* out, const char* hex, size_t len, int mont);
int ecc_load(const mont_t* f, const curve_t* c, size_t len, const uint8_t* point, point_t* q);
void ecc_affine(const mont_t* f, const point_t* p, uint8_t* x, uint8_t* y, size_t len);

/* point.c */
void ecc_double(const mont_t* f, point_t* r, const point_t* a);
void ecc_add(const mont_t* f, point_t* r, const point_t* a, const point_t* b);
void ecc_mul(const mont_t* f, point_t* r, const uint8_t* scalar, size_t len, const point_t* p);

#endif
