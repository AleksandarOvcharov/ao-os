#ifndef ECC_H
#define ECC_H

/* The NIST curves P-256 and P-384 (Jacobian coordinates, a = -3). One curve at a time: ecc_select(). */

#include "crypto.h"
#include "../bignum.h"
#include "string.h"

#define L 12     /* limbs of P-384 */

typedef struct { uint32_t x[L], y[L], z[L]; } point_t;   /* z = 0: infinity */

typedef struct { const char* p; const char* n; const char* b; const char* gx; const char* gy; } curve_t;

extern mont_t ecc_field, ecc_order;

/* curve.c */
const curve_t* ecc_curve(int curve_bytes);              /* 32 or 48; else 0 */
void ecc_select(const curve_t* c, size_t len);
void ecc_constant(uint32_t* out, const char* hex, size_t len, int mont);
int ecc_load(const curve_t* c, size_t len, const uint8_t* point, point_t* q);
void ecc_affine(const point_t* p, uint8_t* x, uint8_t* y, size_t len);

/* point.c */
void ecc_double(point_t* r, const point_t* a);
void ecc_add(point_t* r, const point_t* a, const point_t* b);
void ecc_mul(point_t* r, const uint8_t* scalar, size_t len, const point_t* p);

#endif
