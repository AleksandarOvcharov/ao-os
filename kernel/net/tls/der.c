/* Reading DER, with every length checked against what is left. */
#include "tls_internal.h"

int der_next(span_t* in, uint8_t* tag, span_t* content, span_t* all) {
    const uint8_t* p = in->p;
    size_t n = in->n;
    if (n < 2 || (p[0] & 0x1f) == 0x1f) return -1;       /* no multi-byte tags */
    size_t len = p[1], hdr = 2;
    if (len & 0x80) {
        size_t bytes = len & 0x7f;
        if (bytes == 0 || bytes > 3 || n < 2 + bytes) return -1;
        len = 0;
        for (size_t i = 0; i < bytes; i++) len = (len << 8) | p[2 + i];
        hdr += bytes;
    }
    if (len > n - hdr) return -1;
    *tag = p[0];
    content->p = p + hdr;
    content->n = len;
    if (all) { all->p = p; all->n = hdr + len; }
    in->p = p + hdr + len;
    in->n = n - hdr - len;
    return 0;
}

int der_expect(span_t* in, uint8_t tag, span_t* content) {
    uint8_t got;
    if (der_next(in, &got, content, 0) != 0 || got != tag) return -1;
    return 0;
}

int span_is(span_t s, const void* bytes, size_t n) {
    return s.n == n && memcmp(s.p, bytes, n) == 0;
}
