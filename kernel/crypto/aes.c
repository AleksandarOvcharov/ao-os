/* AES-128-GCM and AES-256-GCM (the key length selects). Table
 * based S-box, so not hardened against cache timing. */
#include "crypto.h"
#include "string.h"

static uint8_t sbox[256];

static uint8_t xtime(uint8_t a) { return (uint8_t)((a << 1) ^ ((a >> 7) * 0x1b)); }

/* The S-box is computed once: inverse in GF(2^8) followed by the affine map. */
static void build_sbox(void) {
    uint8_t p = 1, q = 1;
    do {
        p = (uint8_t)(p ^ xtime(p));                 /* p *= 3 */
        q ^= (uint8_t)(q << 1);                      /* q /= 3 */
        q ^= (uint8_t)(q << 2);
        q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        uint8_t x = q;
        for (int i = 1; i < 5; i++) x ^= (uint8_t)((q << i) | (q >> (8 - i)));
        sbox[p] = x ^ 0x63;
    } while (p != 1);
    __atomic_store_n(&sbox[0], 0x63, __ATOMIC_RELEASE);     /* the last: from here on others use it. Two at once write the same */
}

typedef struct {
    int rounds;                 /* 10 or 14 */
    uint8_t rk[240];
} aes_t;

static void expand(const uint8_t* key, size_t key_len, aes_t* a) {
    uint8_t rcon = 1;
    a->rounds = key_len == 32 ? 14 : 10;
    size_t total = 16 * (size_t)(a->rounds + 1);
    memcpy(a->rk, key, key_len);
    for (size_t i = key_len; i < total; i += 4) {
        uint8_t t[4];
        memcpy(t, a->rk + i - 4, 4);
        if (i % key_len == 0) {
            uint8_t first = t[0];
            t[0] = sbox[t[1]] ^ rcon; t[1] = sbox[t[2]]; t[2] = sbox[t[3]]; t[3] = sbox[first];
            rcon = xtime(rcon);
        } else if (key_len == 32 && i % key_len == 16) {
            for (int j = 0; j < 4; j++) t[j] = sbox[t[j]];
        }
        for (int j = 0; j < 4; j++) a->rk[i + j] = a->rk[i - key_len + j] ^ t[j];
    }
}

static void encrypt(const aes_t* a, const uint8_t in[16], uint8_t out[16]) {
    const uint8_t* rk = a->rk;
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ rk[i];
    for (int round = 1; round <= a->rounds; round++) {
        for (int i = 0; i < 16; i++) t[i] = sbox[s[(i + 4 * (i % 4)) % 16]];   /* sub + shift rows */
        if (round < a->rounds) {
            for (int c = 0; c < 16; c += 4) {                                  /* mix columns */
                uint8_t all = t[c] ^ t[c+1] ^ t[c+2] ^ t[c+3], first = t[c];
                for (int r = 0; r < 4; r++)
                    s[c+r] = t[c+r] ^ all ^ xtime((uint8_t)(t[c+r] ^ (r == 3 ? first : t[c+r+1])));
            }
        } else {
            memcpy(s, t, 16);
        }
        for (int i = 0; i < 16; i++) s[i] ^= rk[16 * round + i];
    }
    memcpy(out, s, 16);
}

/* y = y * h in GF(2^128), bit by bit (GCM's reflected representation). */
static void gmul(uint8_t y[16], const uint8_t h[16]) {
    uint64_t vh = 0, vl = 0, zh = 0, zl = 0;
    for (int i = 0; i < 8; i++) { vh = (vh << 8) | h[i]; vl = (vl << 8) | h[8 + i]; }
    for (int i = 0; i < 128; i++) {
        uint64_t take = 0 - (uint64_t)((y[i / 8] >> (7 - i % 8)) & 1);
        zh ^= vh & take; zl ^= vl & take;
        uint64_t reduce = 0 - (vl & 1);
        vl = (vl >> 1) | (vh << 63);
        vh = (vh >> 1) ^ (0xe100000000000000ULL & reduce);
    }
    for (int i = 0; i < 8; i++) {
        y[i] = (uint8_t)(zh >> (56 - 8 * i));
        y[8 + i] = (uint8_t)(zl >> (56 - 8 * i));
    }
}

static void ghash(uint8_t y[16], const uint8_t h[16], const uint8_t* data, size_t len) {
    while (len) {
        size_t n = len < 16 ? len : 16;
        for (size_t i = 0; i < n; i++) y[i] ^= data[i];
        gmul(y, h);
        data += n; len -= n;
    }
}

static void ctr(const aes_t* a, const uint8_t nonce[12], uint8_t* data, size_t len) {
    uint8_t block[16], stream[16];
    memcpy(block, nonce, 12);
    for (uint32_t counter = 2; len; counter++) {
        for (int i = 0; i < 4; i++) block[12 + i] = (uint8_t)(counter >> (24 - 8 * i));
        encrypt(a, block, stream);
        size_t n = len < 16 ? len : 16;
        for (size_t i = 0; i < n; i++) data[i] ^= stream[i];
        data += n; len -= n;
    }
}

static void gcm_tag(const aes_t* a, const uint8_t nonce[12], const uint8_t* aad, size_t aad_len,
                    const uint8_t* data, size_t len, uint8_t tag[16]) {
    uint8_t h[16] = {0}, y[16] = {0}, lengths[16], j0[16] = {0};
    encrypt(a, h, h);
    ghash(y, h, aad, aad_len);
    ghash(y, h, data, len);
    for (int i = 0; i < 8; i++) {
        lengths[i] = (uint8_t)(((uint64_t)aad_len * 8) >> (56 - 8 * i));
        lengths[8 + i] = (uint8_t)(((uint64_t)len * 8) >> (56 - 8 * i));
    }
    ghash(y, h, lengths, 16);
    memcpy(j0, nonce, 12);
    j0[15] = 1;
    encrypt(a, j0, tag);
    for (int i = 0; i < 16; i++) tag[i] ^= y[i];
}

void aes_gcm_seal(const uint8_t* key, size_t key_len, const uint8_t nonce[12], const uint8_t* aad,
                  size_t aad_len, uint8_t* data, size_t len, uint8_t tag[16]) {
    aes_t a;
    if (!__atomic_load_n(&sbox[0], __ATOMIC_ACQUIRE)) build_sbox();
    expand(key, key_len, &a);
    ctr(&a, nonce, data, len);
    gcm_tag(&a, nonce, aad, aad_len, data, len, tag);
}

int aes_gcm_open(const uint8_t* key, size_t key_len, const uint8_t nonce[12], const uint8_t* aad,
                 size_t aad_len, uint8_t* data, size_t len, const uint8_t tag[16]) {
    aes_t a;
    uint8_t want[16];
    if (!__atomic_load_n(&sbox[0], __ATOMIC_ACQUIRE)) build_sbox();
    expand(key, key_len, &a);
    gcm_tag(&a, nonce, aad, aad_len, data, len, want);
    if (!crypto_equal(want, tag, 16)) return -1;
    ctr(&a, nonce, data, len);
    return 0;
}
