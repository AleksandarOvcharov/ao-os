/* ClientHello, offering TLS 1.3 and 1.2, and the server's answer to it. */
#include "tls_internal.h"
#include "timer.h"

static uint8_t* put16(uint8_t* p, uint32_t v) { *p++ = (uint8_t)(v >> 8); *p++ = (uint8_t)v; return p; }

static uint8_t* put_bytes(uint8_t* p, const void* data, size_t n) { memcpy(p, data, n); return p + n; }

int tls_make_keys(tls_keys_t* k) {
    if (random_bytes(k->random, 32) || random_bytes(k->session, 32) ||
        random_bytes(k->x_priv, 32) || random_bytes(k->p_priv, 32) || random_bytes(k->q_priv, 48))
        return tls_fail("no secure random numbers on this machine");
    x25519_base(k->x_pub, k->x_priv);
    if (ecdh_public(32, k->p_pub, k->p_priv)) return tls_fail("key generation failed");
    return 0;
}

uint32_t tls_client_hello(uint8_t* out, const char* host, const tls_keys_t* k, const tls_session_t* s) {
    size_t hlen = strlen(host);
    uint8_t* p = out + 4;
    p = put16(p, 0x0303);
    p = put_bytes(p, k->random, 32);
    *p++ = 32;
    p = put_bytes(p, k->session, 32);

    static const uint16_t suites[] = {
        SUITE_CHACHA20, SUITE_AES128_GCM,                        /* TLS 1.3 */
        SUITE_ECDHE_ECDSA_CHACHA, SUITE_ECDHE_RSA_CHACHA,        /* TLS 1.2 */
        SUITE_ECDHE_ECDSA_AES128, SUITE_ECDHE_RSA_AES128,
        SUITE_ECDHE_ECDSA_AES256, SUITE_ECDHE_RSA_AES256
    };
    p = put16(p, sizeof(suites));
    for (size_t i = 0; i < sizeof(suites) / 2; i++) p = put16(p, suites[i]);
    *p++ = 1; *p++ = 0;                              /* no compression */

    uint8_t* ext_len = p;
    p += 2;
    net_addr_t address;
    if (!net_parse_addr(host, &address)) {            /* server_name: names only */
        if (hlen && host[hlen - 1] == '.') hlen--;
        p = put16(p, 0);
        p = put16(p, (uint32_t)hlen + 5);
        p = put16(p, (uint32_t)hlen + 3);
        *p++ = 0;
        p = put16(p, (uint32_t)hlen);
        p = put_bytes(p, host, hlen);
    }

    static const uint8_t fixed[] = {
        0x00,0x2b, 0x00,0x05, 0x04, 0x03,0x04, 0x03,0x03,       /* supported_versions: 1.3, 1.2 */
        0x00,0x0a, 0x00,0x08, 0x00,0x06, 0x00,0x1d, 0x00,0x17, 0x00,0x18,  /* groups: x25519, P-256, P-384 */
        0x00,0x0b, 0x00,0x02, 0x01, 0x00,                       /* ec_point_formats */
        0x00,0x17, 0x00,0x00,                                   /* extended_master_secret */
        0xff,0x01, 0x00,0x01, 0x00,                             /* renegotiation_info */
        0x00,0x0d, 0x00,0x14, 0x00,0x12,                        /* signature_algorithms */
            0x04,0x03, 0x05,0x03, 0x08,0x04, 0x08,0x05, 0x08,0x06,
            0x04,0x01, 0x05,0x01, 0x06,0x01, 0x06,0x03,
        0x00,0x10, 0x00,0x0b, 0x00,0x09, 0x08,'h','t','t','p','/','1','.','1',   /* ALPN */
        0x00,0x2d, 0x00,0x02, 0x01, 0x01,                       /* psk_key_exchange_modes: always with new ECDH keys */
    };
    p = put_bytes(p, fixed, sizeof(fixed));

    /* key_share for the two usual groups, so that a 1.3 server need not ask
     * again. (P-384 is listed for 1.2, where it also limits the certificate.) */
    p = put16(p, 0x0033);
    p = put16(p, 2 + 36 + 69);
    p = put16(p, 36 + 69);
    p = put16(p, GROUP_X25519);
    p = put16(p, 32);
    p = put_bytes(p, k->x_pub, 32);
    p = put16(p, GROUP_P256);
    p = put16(p, 65);
    p = put_bytes(p, k->p_pub, 65);

    /* session_ticket: asks a 1.2 server for one, or shows it. It says yes by repeating our session number. */
    uint32_t old = s->version == 0x0303 ? s->ticket_len : 0;
    p = put16(p, 0x0023);
    p = put16(p, old);
    p = put_bytes(p, s->ticket, old);

    uint8_t* binders = 0;
    if (s->version == 0x0304) {                      /* pre_shared_key, which has to be the last */
        uint32_t age = (timer_get_ticks() - s->received) * (1000 / TIMER_HZ) + s->age_add;
        p = put16(p, 0x0029);
        p = put16(p, 2 + 2 + s->ticket_len + 4 + 35);
        p = put16(p, 2 + s->ticket_len + 4);
        p = put16(p, s->ticket_len);
        p = put_bytes(p, s->ticket, s->ticket_len);
        p = put16(p, age >> 16);
        p = put16(p, age);
        binders = p;
        p = put16(p, 33);
        *p++ = 32;
        p += 32;
    }
    put16(ext_len, (uint32_t)(p - ext_len - 2));

    uint32_t body = (uint32_t)(p - out - 4);
    out[0] = HS_CLIENT_HELLO;
    out[1] = 0; out[2] = (uint8_t)(body >> 8); out[3] = (uint8_t)body;
    if (binders) {
        uint8_t th[32];
        hash(HASH_SHA256, out, (size_t)(binders - out), th);
        tls_psk_binder(s->secret, th, binders + 3);
    }
    return body + 4;
}

static int tls13_suite(uint16_t s) { return s == SUITE_CHACHA20 || s == SUITE_AES128_GCM; }

static int tls12_suite(uint16_t s) {
    return s == SUITE_ECDHE_ECDSA_CHACHA || s == SUITE_ECDHE_RSA_CHACHA ||
           s == SUITE_ECDHE_ECDSA_AES128 || s == SUITE_ECDHE_RSA_AES128 ||
           s == SUITE_ECDHE_ECDSA_AES256 || s == SUITE_ECDHE_RSA_AES256;
}

int tls_server_hello(const uint8_t* msg, uint32_t len, const tls_keys_t* k, server_hello_t* out) {
    static const uint8_t retry[8] = {0xcf,0x21,0xad,0x74,0xe5,0x9a,0x61,0x11};
    static const uint8_t downgrade[7] = {'D','O','W','N','G','R','D'};
    reader_t r = { msg + 4, msg + len, 0 };
    memset(out, 0, sizeof(*out));
    uint32_t legacy = tls_number(&r, 2);
    memcpy(out->random, tls_take(&r, 32), 32);
    if (memcmp(out->random, retry, 8) == 0) return tls_fail("the server wants an unsupported key exchange");
    uint32_t id_len = tls_number(&r, 1);
    if (id_len > 32) return tls_fail("malformed ServerHello");
    int echoed = id_len == 32;
    const uint8_t* id = tls_take(&r, id_len);
    echoed = echoed && memcmp(id, k->session, 32) == 0;
    out->suite = (uint16_t)tls_number(&r, 2);
    if (tls_number(&r, 1) != 0) return tls_fail("the server wants compression");

    int version = 0, psk = 0;
    if (!r.bad && r.p < r.end) {                     /* 1.2 may send no extensions */
        uint32_t total = tls_number(&r, 2);
        reader_t ext = { r.p, r.p + total, r.bad || total > (uint32_t)(r.end - r.p) };
        while (!ext.bad && ext.p < ext.end) {
            uint32_t type = tls_number(&ext, 2), n = tls_number(&ext, 2);
            reader_t body = { ext.p, ext.p + n, 0 };
            tls_take(&ext, n);
            if (ext.bad) break;
            if (type == 0x2b) version = (int)tls_number(&body, 2);
            if (type == 0x17) out->extended_master = 1;
            if (type == 0x23) out->ticket = 1;
            if (type == 0x29) {
                if (n != 2 || tls_number(&body, 2) != 0) return tls_fail("bad TLS 1.3 ServerHello");
                psk = 1;
            }
            if (type == 0x33) {
                out->group = (uint16_t)tls_number(&body, 2);
                uint32_t share = tls_number(&body, 2);
                if ((out->group == GROUP_X25519 && share == 32) ||
                    (out->group == GROUP_P256 && share == 65)) {
                    out->share_len = share;
                    memcpy(out->share, tls_take(&body, share), share);
                }
            }
        }
        if (ext.bad) return tls_fail("malformed ServerHello");
    }
    if (r.bad) return tls_fail("malformed ServerHello");

    if (version == 0x0304) {
        if (!echoed || !out->share_len || !tls13_suite(out->suite))
            return tls_fail("bad TLS 1.3 ServerHello");
        out->version = 0x0304;
        out->resumed = psk;
        return 0;
    }
    if (version != 0 || legacy != 0x0303) return tls_fail("the server is older than TLS 1.2");
    /* A server able to do 1.3 marks its random when it is talked down to 1.2,
     * so that an attacker cannot force the older version on us. */
    if (memcmp(out->random + 24, downgrade, 7) == 0) return tls_fail("version downgrade detected");
    if (!tls12_suite(out->suite)) return tls_fail("no common cipher suite");
    out->version = 0x0303;
    out->resumed = echoed;
    return 0;
}

int tls_shared_secret(const tls_keys_t* k, uint16_t group, const uint8_t* share, uint32_t len,
                      uint8_t out[48]) {
    if (group == GROUP_X25519 && len == 32) {
        x25519(out, k->x_priv, share);
        uint8_t any = 0;
        for (int i = 0; i < 32; i++) any |= out[i];
        if (any) return 32;
    } else if (group == GROUP_P256) {
        if (ecdh_shared(32, out, k->p_priv, share, len) == 0) return 32;
    } else if (group == GROUP_P384) {
        if (ecdh_shared(48, out, k->q_priv, share, len) == 0) return 48;
    }
    return tls_fail("bad key share from the server");
}
