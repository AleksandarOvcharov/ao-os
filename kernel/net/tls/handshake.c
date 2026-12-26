/* The handshake: hello, then the path of the version the server chose. */
#include "tls_internal.h"
#include "timer.h"

int tls_handshake(const char* host, uint16_t port) {
    static tls_keys_t keys;
    static uint8_t hello[TLS_HELLO_MAX];
    tls_session_t* s = &tls_hs->session;
    server_hello_t sh;
    uint8_t type, *msg;
    uint32_t len;

    if (strlen(host) == 0 || strlen(host) > TLS_HOST_MAX) return tls_fail("bad host name");
    tls_message_reset();
    if (tls_make_keys(&keys)) return -1;

    s->owner = tls_hs->owner;
    s->port = port;
    strcpy(s->host, host);
    tls_session_take(s);
    uint32_t hello_len = tls_client_hello(hello, host, &keys, s);
    tls_transcript_add(hello, hello_len);
    if (tls_record_write(tls_hs, REC_HANDSHAKE, hello, hello_len)) return -1;

    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_SERVER_HELLO) return tls_fail("expected ServerHello");
    if (tls_server_hello(msg, len, &keys, &sh)) return -1;
    tls_transcript_add(msg, len);
    tls_hs->version = sh.version;
    tls_hs->suite = sh.suite;
    if (!sh.resumed) {                               /* no ticket, or it was refused: everything is checked as usual */
        memset(s->secret, 0, sizeof(s->secret));
        s->ticket_len = 0;
    } else if (s->version != sh.version) {
        return tls_fail("the server resumed a session that never existed");
    /* RFC 5246 7.4.1.3, RFC 7627 5.3. All suites of 1.3 here have the same hash, which is all that has to agree. */
    } else if (sh.version == 0x0303 && (s->suite != sh.suite || !sh.extended_master)) {
        return tls_fail("the server resumed a session differently");
    }

    int r;
    if (sh.version == 0x0304) {
        if (tls_messages_pending()) return tls_fail("data after ServerHello");
        r = tls_handshake13(host, &keys, &sh);
    } else {
        r = tls_handshake12(host, &keys, &sh);
    }
    memset(&keys, 0, sizeof(keys));
    if (r) return r;

    if (!sh.resumed) {
        s->verified = timer_get_ticks();
        s->not_after = tls_certificate_end();
    }
    s->version = sh.version;
    s->suite = sh.suite;
    if (sh.version == 0x0303) {
        /* RFC 7627 5.3: a session without the extended master secret is better not resumed. */
        if (s->ticket_len && sh.extended_master) tls_session_keep(s, s->secret);
        memset(s, 0, sizeof(*s));
    }
    return 0;
}
