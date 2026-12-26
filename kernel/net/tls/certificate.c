/* The server's Certificate message and the check of its chain. */
#include "tls_internal.h"
#include "rtc.h"

uint64_t tls_certificate_end(void) { return tls_shake()->certs[0].not_after; }

uint64_t tls_now(void) {
    rtc_time_t t;
    rtc_read(&t);                                    /* the clock is taken as UTC */
    return ((((((uint64_t)t.year * 100 + t.month) * 100 + t.day) * 100 + t.hour) * 100
             + t.minute) * 100) + t.second;
}

/* Parses the Certificate message into certs[]; returns how many. */
static int read_certificates(const uint8_t* msg, uint32_t len, int tls13) {
    uint8_t* cert_msg = tls_shake()->cert_msg;
    cert_t* certs = tls_shake()->certs;
    memcpy(cert_msg, msg, len);
    reader_t r = { cert_msg + 4, cert_msg + len, 0 };
    if (tls13) tls_take(&r, tls_number(&r, 1));      /* request context */
    uint32_t list = tls_number(&r, 3);
    if (r.bad || list != (uint32_t)(r.end - r.p)) return tls_fail("malformed certificate list");
    int count = 0;
    while (!r.bad && r.p < r.end) {
        uint32_t n = tls_number(&r, 3);
        const uint8_t* der = r.p;
        if ((size_t)(r.end - r.p) < n) return tls_fail("malformed certificate list");
        r.p += n;
        if (tls13) tls_take(&r, tls_number(&r, 2));  /* per-certificate extensions */
        if (count < TLS_MAX_CERTS && x509_parse(der, n, &certs[count]) == 0) count++;
        else if (count == 0) return tls_fail("cannot read the server's certificate");
    }
    return count ? count : tls_fail("the server sent no certificate");
}

int tls_server_certificate(const uint8_t* msg, uint32_t len, int tls13, const char* host,
                           const pubkey_t** key) {
    const cert_t* certs = tls_shake()->certs;
    int count = read_certificates(msg, len, tls13);
    if (count < 0) return -1;
    if (tls_verify_chain(certs, count, host, tls_now())) return -1;
    *key = &certs[0].key;
    return 0;
}
