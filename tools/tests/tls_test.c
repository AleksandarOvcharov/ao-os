/* Host harness for kernel/crypto and kernel/net/tls, built by test-tls.sh:
 *   tls_test vectors                        published test vectors
 *   tls_test random                         the generator and its seeding
 *   tls_test verify ALG pub.der msg sig     one signature made by openssl
 *   tls_test damage leaf.der inter.der pub.der msg sig     what a server sends, damaged
 *   tls_test get HOST PORT PATH out         HTTPS GET against 127.0.0.1
 * The kernel's TCP, timer and clock are replaced by sockets and libc. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define closesocket close
#endif
#include "tls_internal.h"
#include "rtc.h"
#include "entropy.h"

static int failures;

/* ── Kernel stand-ins ─────────────────────────────────────────────────── */

uint32_t timer_get_ticks(void) {
    return (uint32_t)(clock() * 100 / CLOCKS_PER_SEC);
}

void rtc_read(rtc_time_t* t) {
    time_t now = time(0);
    struct tm* g = gmtime(&now);
    t->second = (uint8_t)g->tm_sec;  t->minute = (uint8_t)g->tm_min;
    t->hour = (uint8_t)g->tm_hour;   t->day = (uint8_t)g->tm_mday;
    t->month = (uint8_t)(g->tm_mon + 1);
    t->year = (uint16_t)(g->tm_year + 1900);
    t->weekday = (uint8_t)g->tm_wday;
}

static net_host_t here = { .a = {{{0,0,0,0,0,0,0,0,0,0,0xFF,0xFF,127,0,0,1}}}, .n = 1 };

int net_tcp_open_for(net_host_t* to, uint16_t port, uint64_t owner) {
    (void)owner;
    int s = (int)socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(net_to_v4(to->a[0]));
    return s >= 0 && connect(s, (struct sockaddr*)&a, sizeof(a)) == 0 ? s : -1;
}

int net_tcp_write(int h, const void* data, uint32_t len) {
    return (int)send(h, data, (int)len, 0);
}

int net_tcp_read(int h, void* buf, uint32_t max, uint32_t timeout_ticks) {
    fd_set set;
    struct timeval tv = { (long)(timeout_ticks / 100), (long)(timeout_ticks % 100) * 10000 };
    FD_ZERO(&set);
    FD_SET(h, &set);
    if (select(h + 1, &set, 0, 0, &tv) <= 0) return 0;
    int n = (int)recv(h, buf, (int)max, 0);
    return n > 0 ? n : -1;
}

void net_tcp_release(int h) { closesocket(h); }
int net_tcp_ready(int h) { (void)h; return 0; }

static int stopped_clock;           /* to check that a dead source is refused */
static uint64_t frozen = 12345;

uint64_t arch_cycles(void) { return stopped_clock ? frozen : __builtin_ia32_rdtsc(); }
uint32_t arch_pit_count(void) { return (uint32_t)clock(); }
int arch_hw_random(uint64_t* out) { (void)out; return 0; }
uint64_t arch_irq_save(void) { return 0; }
void arch_irq_restore(uint64_t flags) { (void)flags; }

/* ── The random generator ─────────────────────────────────────────────── */

static int randomness(void) {
    static uint8_t a[100000], b[64];
    stopped_clock = 1;
    if (random_bytes(b, sizeof(b)) != -1) { printf("FAIL: seeded from a stopped clock\n"); return 1; }
    stopped_clock = 0;
    if (random_bytes(a, sizeof(a)) != 0) { printf("FAIL: no seed\n"); return 1; }
    long ones = 0;
    for (size_t i = 0; i < sizeof(a); i++) ones += __builtin_popcount(a[i]);
    if (ones < 396000 || ones > 404000) { printf("FAIL: biased output (%ld)\n", ones); return 1; }
    if (random_bytes(b, sizeof(b)) != 0 || memcmp(a, b, sizeof(b)) == 0) { printf("FAIL: repeated output\n"); return 1; }
    /* Even with the clock stopped again, the key moves on with every request. */
    stopped_clock = 1;
    random_bytes(a, 64);
    random_bytes(b, 64);
    entropy_event(ENTROPY_KEYBOARD);
    if (memcmp(a, b, 64) == 0) { printf("FAIL: key not replaced\n"); return 1; }
    return 0;
}

/* ── Known answers ────────────────────────────────────────────────────── */

static size_t unhex(const char* s, uint8_t* out) {
    size_t n = 0;
    for (; s[0] && s[1]; s += 2) {
        unsigned v;
        sscanf(s, "%2x", &v);
        out[n++] = (uint8_t)v;
    }
    return n;
}

static void expect(const char* name, const uint8_t* got, const char* hex) {
    uint8_t want[256];
    size_t n = unhex(hex, want);
    if (memcmp(got, want, n) == 0) return;
    printf("FAIL: %s\n", name);
    failures++;
}

static void vectors(void) {
    uint8_t out[256], key[64], nonce[16], aad[32], data[256], tag[16], pt[256];
    size_t n, an;

    hash(HASH_SHA256, "abc", 3, out);
    expect("sha256", out, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    hash(HASH_SHA384, "abc", 3, out);
    expect("sha384", out, "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed"
                          "8086072ba1e7cc2358baeca134c825a7");
    hash(HASH_SHA512, "abc", 3, out);
    expect("sha512", out, "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                          "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    hmac_sha256((const uint8_t*)"Jefe", 4, "what do ya want for nothing?", 28, out);
    expect("hmac (RFC 4231)", out, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    /* RFC 8439 2.8.2 */
    const char* text = "Ladies and Gentlemen of the class of '99: If I could offer you "
                       "only one tip for the future, sunscreen would be it.";
    n = strlen(text);
    unhex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f", key);
    unhex("070000004041424344454647", nonce);
    an = unhex("50515253c0c1c2c3c4c5c6c7", aad);
    memcpy(data, text, n);
    chacha_poly_seal(key, nonce, aad, an, data, n, tag);
    expect("chacha20 ciphertext", data, "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6");
    expect("poly1305 tag", tag, "1ae10b594f09e26a7e902ecbd0600691");
    if (chacha_poly_open(key, nonce, aad, an, data, n, tag) != 0 || memcmp(data, text, n) != 0) {
        printf("FAIL: chacha20-poly1305 open\n");
        failures++;
    }
    tag[0] ^= 1;
    if (chacha_poly_open(key, nonce, aad, an, data, n, tag) == 0) {
        printf("FAIL: chacha20-poly1305 accepted a bad tag\n");
        failures++;
    }

    /* The GCM specification, test case 4. */
    unhex("feffe9928665731c6d6a8f9467308308", key);
    unhex("cafebabefacedbaddecaf888", nonce);
    an = unhex("feedfacedeadbeeffeedfacedeadbeefabaddad2", aad);
    n = unhex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
              "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39", pt);
    memcpy(data, pt, n);
    aes_gcm_seal(key, 16, nonce, aad, an, data, n, tag);
    expect("aes-gcm ciphertext", data, "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e"
                                       "21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091");
    expect("aes-gcm tag", tag, "5bc94fbc3221a5db94fae95ae7121a47");
    if (aes_gcm_open(key, 16, nonce, aad, an, data, n, tag) != 0 || memcmp(data, pt, n) != 0) {
        printf("FAIL: aes-gcm open\n");
        failures++;
    }

    /* Test case 16: the same with a 256 bit key. */
    unhex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308", key);
    memcpy(data, pt, n);
    aes_gcm_seal(key, 32, nonce, aad, an, data, n, tag);
    expect("aes-256-gcm ciphertext", data, "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
                                           "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662");
    expect("aes-256-gcm tag", tag, "76fc6ece0f4e1768cddf8853bb2d551b");
    if (aes_gcm_open(key, 32, nonce, aad, an, data, n, tag) != 0 || memcmp(data, pt, n) != 0) {
        printf("FAIL: aes-256-gcm open\n");
        failures++;
    }

    hmac(HASH_SHA384, (const uint8_t*)"Jefe", 4, "what do ya want for nothing?", 28, out);
    expect("hmac-sha384 (RFC 4231)", out, "af45d2e376484031617f78d2b58a6b1b9c7ef464f5a01b47e42ec3736322445e"
                                          "8e2240ca5e69e2c78b3239ecfab21649");

    /* RFC 7748 6.1 */
    unhex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", key);
    x25519_base(out, key);
    expect("x25519 public", out, "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    unhex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", data);
    x25519(out, key, data);
    expect("x25519 shared", out, "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
}

/* ── Signatures and HTTPS ─────────────────────────────────────────────── */

static size_t slurp(const char* path, uint8_t* buf, size_t max) {
    FILE* f = fopen(path, "rb");
    if (!f) { perror(path); exit(2); }
    size_t n = fread(buf, 1, max, f);
    fclose(f);
    return n;
}

static int verify(char** argv) {
    static uint8_t der[2048], msg[4096], sig[1024];
    span_t in = { der, slurp(argv[1], der, sizeof(der)) }, spki;
    size_t mn = slurp(argv[2], msg, sizeof(msg));
    span_t s = { sig, slurp(argv[3], sig, sizeof(sig)) };
    pubkey_t key;
    uint16_t alg = (uint16_t)strtoul(argv[0], 0, 16);
    if (der_expect(&in, DER_SEQUENCE, &spki) || x509_parse_key(spki, &key)) return 2;
    if (tls_check_signature(&key, alg, msg, mn, s) != 0) return 1;
    msg[0] ^= 1;                                  /* a changed message must fail */
    return tls_check_signature(&key, alg, msg, mn, s) == 0 ? 3 : 0;
}

static void damage(uint8_t* p, size_t len) {
    static const uint8_t nasty[] = {0, 1, 0x7F, 0x80, 0x82, 0xFF};
    for (int n = 1 + rand() % 3; n; n--) p[(size_t)rand() % len] = rand() % 2 ? nasty[rand() % 6] : (uint8_t)rand();
}

/* With nothing behind it that could be read unnoticed. */
static uint8_t* alone(const uint8_t* p, size_t len) {
    uint8_t* copy = malloc(len ? len : 1);
    if (!copy) exit(2);
    memcpy(copy, p, len);
    return copy;
}

/* Anything may be refused, but nothing may crash or hang, and no certificate may be believed that was changed. */
static int damaged(char** argv) {
    static uint8_t der[2][2048], list[5000], pub[2048], msg[4096], sig[1024];
    size_t n[2], len = 8, pn = slurp(argv[2], pub, sizeof(pub)), mn = slurp(argv[3], msg, sizeof(msg)), sn = slurp(argv[4], sig, sizeof(sig));
    cert_t good, c;
    int parsed = 0, believed = 0, hellos = 0;
    const pubkey_t* key;
    srand(1);
    for (int i = 0; i < 2; i++) {                 /* the message Certificate of TLS 1.3 */
        n[i] = slurp(argv[i], der[i], sizeof(der[i]));
        list[len++] = 0; list[len++] = (uint8_t)(n[i] >> 8); list[len++] = (uint8_t)n[i];
        memcpy(list + len, der[i], n[i]);
        len += n[i] + 2;                          /* no extensions */
    }
    list[6] = (uint8_t)((len - 8) >> 8); list[7] = (uint8_t)(len - 8);
    if (tls_server_certificate(list, (uint32_t)len, 1, "ao.test", &key) || x509_parse(der[0], n[0], &good)) { printf("FAIL: the undamaged chain: %s\n", tls_error()); return 1; }

    for (int i = 0; i < 40000; i++) {
        size_t cut = rand() % 4 ? n[i % 2] : (size_t)rand() % n[i % 2];
        uint8_t* copy = alone(der[i % 2], cut);
        if (cut) damage(copy, cut);
        if (x509_parse(copy, cut, &c) == 0) {
            parsed++;
            tls_host_matches(&c, "a.wild.ao.test"); tls_host_matches(&c, "127.0.0.1"); tls_host_matches(&c, "::1");
        }
        free(copy);

        static tls_keys_t keys;                   /* its session is all zeros, and so is the server's echo */
        static const uint8_t extensions[] = {0, 0x2b, 0, 2, 3, 4, 0, 0x33, 0, 36, 0, 0x1d, 0, 32};
        server_hello_t hello;
        uint8_t m[4 + 2 + 32 + 33 + 3 + 2 + 46] = {HS_SERVER_HELLO, 0, 0, 0, 3, 3};
        memset(m + 6, 7, 32);
        m[38] = 32; m[71] = 0x13; m[72] = 1; m[75] = 46;
        memcpy(m + 76, extensions, sizeof(extensions));
        if (rand() % 8) damage(m + 4, sizeof(m) - 4);
        cut = rand() % 4 ? sizeof(m) : 4 + (size_t)rand() % (sizeof(m) - 4);
        copy = alone(m, cut);
        hellos += tls_server_hello(copy, (uint32_t)cut, &keys, &hello) == 0;
        free(copy);
    }
    for (int i = 0; i < 300; i++) {
        uint8_t* copy = alone(list, len);
        damage(copy + 4, len - 4);
        if (tls_server_certificate(copy, (uint32_t)len, 1, "ao.test", &key) == 0) {
            believed++;
            if (x509_parse(copy + 11, n[0], &c) || c.tbs.n != good.tbs.n || memcmp(c.tbs.p, good.tbs.p, good.tbs.n)) { printf("FAIL: a changed certificate was believed\n"); return 1; }
        }
        free(copy);

        copy = alone(pub, pn);                    /* the server chooses its key and the signature */
        uint8_t* s = alone(sig, sn);
        damage(i % 2 ? copy : s, i % 2 ? pn : sn);
        span_t in = { copy, pn }, spki, signature = { s, sn };
        pubkey_t k;
        if (!der_expect(&in, DER_SEQUENCE, &spki) && !x509_parse_key(spki, &k)) tls_check_signature(&k, SIG_RSA_SHA256, msg, mn, signature);
        free(copy); free(s);
    }
    printf("damaged: %d certificates read, %d chains believed, %d hellos taken\n", parsed, believed, hellos);
    return !(parsed > 1000 && hellos > 1000);
}

static int get(const char* host, int port, const char* path, const char* out) {
    char request[512];
    static uint8_t buf[4096];
    int h = tls_open(host, &here, (uint16_t)port);
    if (h < 0) {
        printf("%s\n", tls_error());
        return 1;
    }
    int n = snprintf(request, sizeof(request), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
    if (tls_write(h, request, (uint32_t)n) != 0) return 1;
    FILE* f = fopen(out, "wb");
    int r;
    while ((r = tls_read(h, buf, sizeof(buf), 500)) > 0) fwrite(buf, 1, (size_t)r, f);
    fclose(f);
    tls_close(h);
    if (r != -1) {
        printf("no clean end: %s\n", r == 0 ? "timeout" : tls_error());
        return 1;
    }
    return 0;
}

/* As many connections as fit, read in turns: each must get its own answer. */
static int many(const char* host, int port, const char* path) {
    int h[TLS_MAX_CONNS], done[TLS_MAX_CONNS] = {0}, open = TLS_MAX_CONNS;
    static uint8_t got[TLS_MAX_CONNS][300000];
    size_t have[TLS_MAX_CONNS] = {0};
    char request[512];
    int n = snprintf(request, sizeof(request), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
    for (int i = 0; i < TLS_MAX_CONNS; i++) {
        h[i] = tls_open(host, &here, (uint16_t)port);
        if (h[i] < 0 || tls_write(h[i], request, (uint32_t)n)) { printf("connection %d: %s\n", i, tls_error()); return 1; }
    }
    if (tls_open(host, &here, (uint16_t)port) != -1 || strcmp(tls_error(), "too many TLS connections")) {
        printf("FAIL: a connection too many was accepted\n");
        return 1;
    }
    while (open) {
        for (int i = 0; i < TLS_MAX_CONNS; i++) {
            if (done[i]) continue;
            int r = tls_read(h[i], got[i] + have[i], 999, 500);
            if (r > 0) { have[i] += (size_t)r; continue; }
            if (r != -1) { printf("connection %d did not end cleanly: %s\n", i, tls_error()); return 1; }
            tls_close(h[i]);
            done[i] = 1;
            open--;
        }
    }
    for (int i = 1; i < TLS_MAX_CONNS; i++)
        if (have[i] != have[0] || memcmp(got[i], got[0], have[0])) { printf("FAIL: answers differ\n"); return 1; }
    printf("%lu\n", (unsigned long)have[0]);
    return have[0] < 200000;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    if (argc == 2 && strcmp(argv[1], "vectors") == 0) {
        vectors();
        return failures != 0;
    }
    if (argc == 2 && strcmp(argv[1], "random") == 0) return randomness();
    if (argc == 6 && strcmp(argv[1], "verify") == 0) return verify(argv + 2);
    if (argc == 7 && strcmp(argv[1], "damage") == 0) return damaged(argv + 2);
    if (argc == 5 && strcmp(argv[1], "many") == 0) return many(argv[2], atoi(argv[3]), argv[4]);
    if (argc == 6 && strcmp(argv[1], "get") == 0) return get(argv[2], atoi(argv[3]), argv[4], argv[5]);
    return 2;
}
