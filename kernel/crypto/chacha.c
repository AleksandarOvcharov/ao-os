/* ChaCha20 (RFC 8439). */
#include "crypto.h"

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define QR(a, b, c, d) \
    a += b; d = ROL(d ^ a, 16); c += d; b = ROL(b ^ c, 12); \
    a += b; d = ROL(d ^ a, 8);  c += d; b = ROL(b ^ c, 7);

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t* data, size_t len) {
    uint32_t st[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    for (int i = 0; i < 8; i++) st[4 + i] = le32(key + 4 * i);
    for (int i = 0; i < 3; i++) st[13 + i] = le32(nonce + 4 * i);
    st[12] = counter;

    while (len) {
        uint32_t x[16];
        for (int i = 0; i < 16; i++) x[i] = st[i];
        for (int r = 0; r < 10; r++) {
            QR(x[0], x[4], x[8],  x[12]); QR(x[1], x[5], x[9],  x[13]);
            QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
            QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]);
            QR(x[2], x[7], x[8],  x[13]); QR(x[3], x[4], x[9],  x[14]);
        }
        for (int i = 0; i < 16; i++) x[i] += st[i];
        size_t n = len < 64 ? len : 64;
        for (size_t i = 0; i < n; i++) data[i] ^= (uint8_t)(x[i / 4] >> (8 * (i % 4)));
        data += n;
        len -= n;
        st[12]++;
    }
}
