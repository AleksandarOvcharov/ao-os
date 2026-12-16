/* The handshake: hello, then the path of the version the server chose. */
#include "tls_internal.h"

int tls_handshake(const char* host) {
    static tls_keys_t keys;
    static uint8_t hello[640];
    server_hello_t sh;
    uint8_t type, *msg;
    uint32_t len;

    if (strlen(host) == 0 || strlen(host) > 200) return tls_fail("bad host name");
    tls_message_reset();
    if (tls_make_keys(&keys)) return -1;

    uint32_t hello_len = tls_client_hello(hello, host, &keys);
    tls_transcript_add(hello, hello_len);
    if (tls_record_write(tls_hs, REC_HANDSHAKE, hello, hello_len)) return -1;

    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_SERVER_HELLO) return tls_fail("expected ServerHello");
    if (tls_server_hello(msg, len, &keys, &sh)) return -1;
    tls_transcript_add(msg, len);
    tls_hs->version = sh.version;
    tls_hs->suite = sh.suite;

    int r;
    if (sh.version == 0x0304) {
        if (tls_messages_pending()) return tls_fail("data after ServerHello");
        r = tls_handshake13(host, &keys, &sh);
    } else {
        r = tls_handshake12(host, &keys, &sh);
    }
    memset(&keys, 0, sizeof(keys));
    return r;
}
