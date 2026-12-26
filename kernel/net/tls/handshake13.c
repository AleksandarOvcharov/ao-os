/* The rest of a TLS 1.3 handshake after ServerHello: one round trip, no
 * early data, no client certificate. */
#include "tls_internal.h"

/* CertificateVerify signs 64 spaces, a label, a zero and the transcript. */
static int check_certificate_verify(const pubkey_t* key, const uint8_t* msg, uint32_t len,
                                    const uint8_t th[32]) {
    static const char label[] = "TLS 1.3, server CertificateVerify";
    uint8_t content[64 + sizeof(label) + 32];
    memset(content, ' ', 64);
    memcpy(content + 64, label, sizeof(label));
    memcpy(content + 64 + sizeof(label), th, 32);

    reader_t r = { msg + 4, msg + len, 0 };
    uint16_t alg = (uint16_t)tls_number(&r, 2);
    uint32_t n = tls_number(&r, 2);
    span_t sig = { r.p, n };
    tls_take(&r, n);
    /* PKCS#1 v1.5 is for certificates only in TLS 1.3. */
    if (r.bad || (alg & 0xff) == 0x01 ||
        tls_check_signature(key, alg, content, sizeof(content), sig) != 0)
        return tls_fail("the server could not prove it owns its certificate");
    return 0;
}

/* The server's certificate, and the proof that it is its own. */
static int server_proof(const char* host, int* wants_certificate) {
    uint8_t type, *msg, th[32];
    uint32_t len;
    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type == HS_CERTIFICATE_REQUEST) {
        *wants_certificate = 1;
        tls_transcript_add(msg, len);
        if (tls_next_message(&type, &msg, &len)) return -1;
    }
    if (type != HS_CERTIFICATE) return tls_fail("expected Certificate");
    tls_transcript_add(msg, len);
    const pubkey_t* key;
    if (tls_server_certificate(msg, len, 1, host, &key)) return -1;

    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_CERTIFICATE_VERIFY) return tls_fail("expected CertificateVerify");
    tls_transcript_hash(th);
    if (check_certificate_verify(key, msg, len, th)) return -1;
    tls_transcript_add(msg, len);
    return 0;
}

int tls_handshake13(const char* host, const tls_keys_t* k, const server_hello_t* sh) {
    uint8_t shared[48], th[32], client_hs[32], server_hs[32], master[32], client_app[32], server_app[32];
    uint8_t type, *msg;
    uint32_t len;

    /* Only x25519 and P-256 shares get this far: both secrets have 32 bytes. */
    if (tls_shared_secret(k, sh->group, sh->share, sh->share_len, shared) != 32) return -1;
    tls_transcript_hash(th);
    static const uint8_t no_psk[32];
    tls_handshake_secrets(sh->resumed ? tls_hs->session.secret : no_psk, shared, th, client_hs, server_hs, master);
    tls_set_traffic(&tls_hs->in, server_hs, tls_hs->suite);
    tls_set_traffic(&tls_hs->out, client_hs, tls_hs->suite);
    tls_hs->encrypt_in = 1;
    tls_hs->encrypt_out = 1;

    if (tls_next_message(&type, &msg, &len)) return -1;
    if (type != HS_ENCRYPTED_EXTENSIONS) return tls_fail("expected EncryptedExtensions");
    tls_transcript_add(msg, len);

    /* In a resumed session the key of the ticket is the proof: whoever has it was checked then. */
    int wants_certificate = 0;
    if (!sh->resumed && server_proof(host, &wants_certificate)) return -1;

    if (tls_next_message(&type, &msg, &len)) return -1;
    uint8_t mac[32];
    tls_transcript_hash(th);
    tls_finished_mac(server_hs, th, mac);
    if (type != HS_FINISHED || len != 36 || !crypto_equal(mac, msg + 4, 32))
        return tls_fail("the handshake was tampered with");
    tls_transcript_add(msg, len);
    if (tls_messages_pending()) return tls_fail("data after Finished");

    tls_transcript_hash(th);
    tls_application_secrets(master, th, client_app, server_app);

    if (wants_certificate) {                         /* answer: we have none */
        static const uint8_t none[8] = {HS_CERTIFICATE, 0, 0, 4, 0, 0, 0, 0};
        tls_transcript_add(none, sizeof(none));
        if (tls_record_write(tls_hs, REC_HANDSHAKE, none, sizeof(none))) return -1;
    }
    uint8_t finished[36] = {HS_FINISHED, 0, 0, 32};
    tls_transcript_hash(th);
    tls_finished_mac(client_hs, th, finished + 4);
    if (tls_record_write(tls_hs, REC_HANDSHAKE, finished, sizeof(finished))) return -1;
    tls_transcript_add(finished, sizeof(finished));
    tls_transcript_hash(th);
    tls_resumption_secret(master, th, tls_hs->session.secret);

    tls_set_traffic(&tls_hs->in, server_app, tls_hs->suite);
    tls_set_traffic(&tls_hs->out, client_app, tls_hs->suite);
    memset(shared, 0, sizeof(shared));
    memset(master, 0, sizeof(master));
    return 0;
}
