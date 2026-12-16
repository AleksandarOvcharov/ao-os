/* The parts of an X.509 v3 certificate (RFC 5280) that verification needs. */
#include "tls_internal.h"

static const uint8_t OID_RSA[]    = {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01};
static const uint8_t OID_EC[]     = {0x2a,0x86,0x48,0xce,0x3d,0x02,0x01};
static const uint8_t OID_P256[]   = {0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07};
static const uint8_t OID_P384[]   = {0x2b,0x81,0x04,0x00,0x22};
static const uint8_t OID_EKU_SERVER[] = {0x2b,0x06,0x01,0x05,0x05,0x07,0x03,0x01};

static uint16_t signature_algorithm(span_t oid) {
    static const struct { uint8_t len; uint8_t oid[9]; uint16_t alg; } known[] = {
        {9, {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0b}, SIG_RSA_SHA256},
        {9, {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0c}, SIG_RSA_SHA384},
        {9, {0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x0d}, SIG_RSA_SHA512},
        {8, {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x02}, SIG_ECDSA_SHA256},
        {8, {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x03}, SIG_ECDSA_SHA384},
        {8, {0x2a,0x86,0x48,0xce,0x3d,0x04,0x03,0x04}, SIG_ECDSA_SHA512},
    };
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (span_is(oid, known[i].oid, known[i].len)) return known[i].alg;
    return 0;
}

/* A BIT STRING with a whole number of bytes. */
static int bit_string(span_t* in, span_t* out) {
    if (der_expect(in, DER_BITS, out) != 0 || out->n < 1 || out->p[0] != 0) return -1;
    out->p++;
    out->n--;
    return 0;
}

int x509_parse_key(span_t spki, pubkey_t* out) {
    span_t alg, oid, bits;
    memset(out, 0, sizeof(*out));
    if (der_expect(&spki, DER_SEQUENCE, &alg) || der_expect(&alg, DER_OID, &oid) || bit_string(&spki, &bits))
        return -1;
    if (span_is(oid, OID_RSA, sizeof(OID_RSA))) {
        span_t seq;
        if (der_expect(&bits, DER_SEQUENCE, &seq) || der_expect(&seq, DER_INTEGER, &out->n) ||
            der_expect(&seq, DER_INTEGER, &out->e)) return -1;
        out->type = KEY_RSA;
    } else if (span_is(oid, OID_EC, sizeof(OID_EC))) {
        span_t curve;
        if (der_expect(&alg, DER_OID, &curve)) return -1;
        if (span_is(curve, OID_P256, sizeof(OID_P256))) out->type = KEY_P256;
        else if (span_is(curve, OID_P384, sizeof(OID_P384))) out->type = KEY_P384;
        out->point = bits;
    }
    return 0;          /* an unknown key type stays KEY_NONE and verifies nothing */
}

static int two_digits(const uint8_t* p) {
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return -1;
    return (p[0] - '0') * 10 + (p[1] - '0');
}

/* UTCTime YYMMDDhhmmssZ or GeneralizedTime YYYYMMDDhhmmssZ. */
static int parse_time(span_t* in, uint64_t* out) {
    uint8_t tag;
    span_t t;
    if (der_next(in, &tag, &t, 0)) return -1;
    uint64_t year;
    if (tag == DER_UTCTIME && t.n == 13) {
        int yy = two_digits(t.p);
        if (yy < 0) return -1;
        year = (uint64_t)(yy < 50 ? 2000 + yy : 1900 + yy);
        t.p += 2;
    } else if (tag == DER_GENTIME && t.n == 15) {
        int hi = two_digits(t.p), lo = two_digits(t.p + 2);
        if (hi < 0 || lo < 0) return -1;
        year = (uint64_t)(hi * 100 + lo);
        t.p += 4;
    } else {
        return -1;
    }
    uint64_t v = year;
    for (int i = 0; i < 5; i++) {
        int d = two_digits(t.p + 2 * i);
        if (d < 0) return -1;
        v = v * 100 + (uint64_t)d;
    }
    if (t.p[10] != 'Z') return -1;
    *out = v;
    return 0;
}

static int extension(cert_t* c, span_t oid, int critical, span_t value) {
    span_t seq, v;
    uint8_t tag;
    if (oid.n == 3 && oid.p[0] == 0x55 && oid.p[1] == 0x1d) {
        switch (oid.p[2]) {
        case 0x13:                                   /* basicConstraints */
            if (der_expect(&value, DER_SEQUENCE, &seq)) return -1;
            if (seq.n && seq.p[0] == DER_BOOL) {
                if (der_expect(&seq, DER_BOOL, &v) || v.n != 1) return -1;
                c->is_ca = v.p[0] != 0;
            }
            if (seq.n) {
                if (der_expect(&seq, DER_INTEGER, &v) || v.n != 1 || (v.p[0] & 0x80)) return -1;
                c->path_len = v.p[0];
            }
            return 0;
        case 0x0f:                                   /* keyUsage */
            if (der_expect(&value, DER_BITS, &v) || v.n < 2) return -1;
            c->has_key_usage = 1;
            c->may_sign = (v.p[1] & 0x80) != 0;           /* digitalSignature */
        c->may_sign_certs = (v.p[1] & 0x04) != 0;
            return 0;
        case 0x11:                                   /* subjectAltName */
            return der_expect(&value, DER_SEQUENCE, &c->alt_names);
        case 0x25:                                   /* extKeyUsage */
            if (der_expect(&value, DER_SEQUENCE, &seq)) return -1;
            c->has_eku = 1;
            while (seq.n) {
                if (der_next(&seq, &tag, &v, 0) || tag != DER_OID) return -1;
                if (span_is(v, OID_EKU_SERVER, sizeof(OID_EKU_SERVER))) c->server_auth = 1;
            }
            return 0;
        case 0x1e:                                   /* nameConstraints: not implemented */
            c->refused = 1;
            return 0;
        }
    }
    if (critical) c->refused = 1;
    return 0;
}

int x509_parse(const uint8_t* der, size_t len, cert_t* c) {
    span_t in = { der, len }, cert, tbs, v, alg, oid, outer_alg;
    uint8_t tag;
    memset(c, 0, sizeof(*c));
    c->path_len = -1;

    if (der_expect(&in, DER_SEQUENCE, &cert)) return -1;
    if (der_next(&cert, &tag, &tbs, &c->tbs) || tag != DER_SEQUENCE) return -1;
    if (der_expect(&cert, DER_SEQUENCE, &outer_alg) || der_expect(&outer_alg, DER_OID, &oid)) return -1;
    c->sig_alg = signature_algorithm(oid);
    if (bit_string(&cert, &c->signature)) return -1;

    if (tbs.n && tbs.p[0] == 0xa0 && der_next(&tbs, &tag, &v, 0)) return -1;   /* version */
    if (der_expect(&tbs, DER_INTEGER, &v)) return -1;                          /* serial */
    if (der_expect(&tbs, DER_SEQUENCE, &alg) || der_expect(&alg, DER_OID, &v)) return -1;
    if (!span_is(v, oid.p, oid.n)) return -1;          /* both algorithm fields must agree */
    if (der_next(&tbs, &tag, &v, &c->issuer) || tag != DER_SEQUENCE) return -1;
    if (der_expect(&tbs, DER_SEQUENCE, &v) || parse_time(&v, &c->not_before) || parse_time(&v, &c->not_after))
        return -1;
    if (der_next(&tbs, &tag, &v, &c->subject) || tag != DER_SEQUENCE) return -1;
    if (der_expect(&tbs, DER_SEQUENCE, &v) || x509_parse_key(v, &c->key)) return -1;

    while (tbs.n) {
        span_t wrapper, list, ext;
        if (der_next(&tbs, &tag, &wrapper, 0)) return -1;
        if (tag != 0xa3) continue;                     /* unique identifiers */
        if (der_expect(&wrapper, DER_SEQUENCE, &list)) return -1;
        while (list.n) {
            span_t id, value;
            int critical = 0;
            if (der_expect(&list, DER_SEQUENCE, &ext) || der_expect(&ext, DER_OID, &id)) return -1;
            if (ext.n && ext.p[0] == DER_BOOL) {
                if (der_expect(&ext, DER_BOOL, &v) || v.n != 1) return -1;
                critical = v.p[0] != 0;
            }
            if (der_expect(&ext, DER_OCTETS, &value) || extension(c, id, critical, value)) return -1;
        }
    }
    return 0;
}
