/* Trust: signatures, the chain up to a built-in root, the host name and the
 * validity period. Anything not understood is refused. */
#include "tls_internal.h"

int tls_check_signature(const pubkey_t* key, uint16_t alg, const uint8_t* data, size_t len, span_t sig) {
    hash_alg_t h;
    switch (alg) {
    case SIG_RSA_SHA256: case SIG_ECDSA_SHA256: case SIG_PSS_SHA256: h = HASH_SHA256; break;
    case SIG_RSA_SHA384: case SIG_ECDSA_SHA384: case SIG_PSS_SHA384: h = HASH_SHA384; break;
    case SIG_RSA_SHA512: case SIG_ECDSA_SHA512: case SIG_PSS_SHA512: h = HASH_SHA512; break;
    default: return -1;
    }
    uint8_t digest[HASH_MAX_LEN];
    hash(h, data, len, digest);

    if ((alg >> 8) == 0x08 || (alg & 0xff) == 0x01) {
        if (key->type != KEY_RSA) return -1;
        if ((alg >> 8) == 0x08)
            return rsa_verify_pss(key->n.p, key->n.n, key->e.p, key->e.n, sig.p, sig.n, h, digest);
        return rsa_verify_pkcs1(key->n.p, key->n.n, key->e.p, key->e.n, sig.p, sig.n, h, digest);
    }
    if (key->type != KEY_P256 && key->type != KEY_P384) return -1;
    return ecdsa_verify(key->type == KEY_P256 ? 32 : 48, key->point.p, key->point.n,
                        sig.p, sig.n, digest, hash_len(h));
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int same_text(const uint8_t* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (lower((char)a[i]) != lower(b[i])) return 0;
    return 1;
}

/* One dNSName against host. A leading "*." stands for exactly one label and
 * needs at least two labels after it. */
static int name_matches(span_t name, const char* host) {
    size_t hlen = strlen(host);
    if (hlen && host[hlen - 1] == '.') hlen--;
    if (name.n > 2 && name.p[0] == '*' && name.p[1] == '.') {
        size_t dot = 0;
        while (dot < hlen && host[dot] != '.') dot++;
        if (dot == 0 || dot == hlen) return 0;
        size_t rest = hlen - dot;                       /* includes the dot */
        if (rest != name.n - 1 || !same_text(name.p + 1, host + dot, rest)) return 0;
        for (size_t i = 2; i < name.n; i++) if (name.p[i] == '.') return 1;
        return 0;
    }
    return name.n == hlen && same_text(name.p, host, hlen);
}

int tls_parse_ipv4(const char* s, uint8_t out[4]) {
    for (int part = 0; part < 4; part++) {
        unsigned v = 0, digits = 0;
        while (*s >= '0' && *s <= '9' && digits < 3) { v = v * 10 + (unsigned)(*s++ - '0'); digits++; }
        if (!digits || v > 255 || *s != (part < 3 ? '.' : '\0')) return 0;
        out[part] = (uint8_t)v;
        if (part < 3) s++;
    }
    return 1;
}

int tls_host_matches(const cert_t* cert, const char* host) {
    span_t names = cert->alt_names, name;
    uint8_t tag, ip[4];
    int literal = tls_parse_ipv4(host, ip);
    while (names.n) {
        if (der_next(&names, &tag, &name, 0)) return 0;
        if (literal && tag == 0x87 && span_is(name, ip, 4)) return 1;       /* iPAddress */
        if (!literal && tag == 0x82 && name_matches(name, host)) return 1;  /* dNSName */
    }
    return 0;
}

static int in_period(const cert_t* c, uint64_t now) {
    return now >= c->not_before && now <= c->not_after;
}

static int signed_by(const cert_t* c, const pubkey_t* key) {
    return tls_check_signature(key, c->sig_alg, c->tbs.p, c->tbs.n, c->signature) == 0;
}

static int signed_by_root(const cert_t* c) {
    for (int i = 0; i < tls_root_count; i++) {
        const tls_root_t* r = &tls_roots[i];
        if (!span_is(c->issuer, r->subject, r->subject_len)) continue;
        span_t spki = { r->spki, r->spki_len };
        pubkey_t key;
        if (x509_parse_key(spki, &key) == 0 && signed_by(c, &key)) return 1;
    }
    return 0;
}

int tls_verify_chain(const cert_t* certs, int count, const char* host, uint64_t now) {
    const cert_t* cur = &certs[0];
    if (!in_period(cur, now)) return tls_fail("certificate expired or not yet valid (check the date)");
    if (cur->refused) return tls_fail("certificate uses a constraint that is not supported");
    if (cur->has_eku && !cur->server_auth) return tls_fail("certificate is not meant for a server");
    /* Every suite offered has the server sign the handshake. */
    if (cur->has_key_usage && !cur->may_sign) return tls_fail("certificate may not be used for signing");
    if (!tls_host_matches(cur, host)) return tls_fail("certificate is for a different host");

    uint32_t used = 1;
    for (int intermediates = 0; intermediates < TLS_MAX_CERTS; intermediates++) {
        if (signed_by_root(cur)) return 0;

        const cert_t* issuer = 0;
        for (int i = 1; i < count && !issuer; i++) {
            const cert_t* c = &certs[i];
            if ((used >> i) & 1) continue;
            if (!span_is(cur->issuer, c->subject.p, c->subject.n)) continue;
            if (!c->is_ca || c->refused || !in_period(c, now)) continue;
            if (c->has_key_usage && !c->may_sign_certs) continue;
            if (c->path_len >= 0 && intermediates > c->path_len) continue;
            if (!signed_by(cur, &c->key)) continue;
            used |= 1u << i;
            issuer = c;
        }
        if (!issuer) break;
        cur = issuer;
    }
    return tls_fail("certificate is not signed by a trusted authority");
}
