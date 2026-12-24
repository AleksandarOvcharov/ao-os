/* Pictures in .bmp files, without system calls: tested on the host by tools/tests/bmp_test.c.
 * Reads 1, 4, 8, 24 and 32 bits without compression; writes 24 bits. */
#ifndef BMP_H
#define BMP_H

#include <stdint.h>

#define BMP_START 1078                  /* so many bytes from the start are enough for bmp_read() */
#define BMP_HEAD  54

typedef struct {
    int w, h, bits, from_top;
    uint32_t data;                      /* where the rows start in the file */
    uint32_t row;                       /* bytes from one to the next */
    uint8_t palette[256][4];            /* blue, green, red */
} bmp_t;

static uint32_t bmp_number(const uint8_t* p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* The first n bytes of a file. 0, or -1: not such a picture, or larger than max_w by max_h. */
static int bmp_read(bmp_t* b, const uint8_t* p, int n, int max_w, int max_h) {
    if (n < BMP_HEAD || p[0] != 'B' || p[1] != 'M') return -1;
    uint32_t head = bmp_number(p + 14), packing = bmp_number(p + 30), colors = bmp_number(p + 46);
    int32_t w = (int32_t)bmp_number(p + 18), h = (int32_t)bmp_number(p + 22);
    b->from_top = h < 0;
    if (head < 40 || head > 1000 || w < 1 || w > max_w || h == 0 || h > max_h || h < -max_h) return -1;
    b->w = w;
    b->h = h < 0 ? -h : h;
    b->bits = p[28] | p[29] << 8;
    if (b->bits != 1 && b->bits != 4 && b->bits != 8 && b->bits != 24 && b->bits != 32) return -1;
    if (packing != 0 && !(packing == 3 && b->bits == 32)) return -1;    /* 3: says which bits are red; nearly always these */
    b->data = bmp_number(p + 10);
    b->row = ((uint32_t)b->w * (uint32_t)b->bits + 31) / 32 * 4;
    if (b->data < 14 + head) return -1;
    for (int i = 0; i < 256; i++) for (int k = 0; k < 4; k++) b->palette[i][k] = 0;
    if (b->bits > 8) return 0;
    if (!colors || colors > 1u << b->bits) colors = 1u << b->bits;
    for (uint32_t i = 0; i < colors && 14 + head + i * 4 + 4 <= (uint32_t)n; i++)
        for (int k = 0; k < 4; k++) b->palette[i][k] = p[14 + head + i * 4 + (uint32_t)k];
    return 0;
}

/* One row of the file into w times blue, green, red. */
static void bmp_unpack(const bmp_t* b, const uint8_t* row, uint8_t* out) {
    for (int x = 0; x < b->w; x++, out += 3) {
        const uint8_t* c;
        if (b->bits >= 24) c = row + x * (b->bits / 8);
        else if (b->bits == 8) c = b->palette[row[x]];
        else if (b->bits == 4) c = b->palette[row[x / 2] >> (x & 1 ? 0 : 4) & 15];
        else c = b->palette[row[x / 8] >> (7 - x % 8) & 1];
        out[0] = c[0];
        out[1] = c[1];
        out[2] = c[2];
    }
}

/* The start of a file with 24 bits; its rows follow from the lowest up, each filled up to a multiple of 4 bytes. */
static void bmp_write_head(uint8_t out[BMP_HEAD], int w, int h) {
    uint32_t size = (uint32_t)(w * 3 + 3) / 4 * 4 * (uint32_t)h;
    uint32_t at[][2] = { { 2, size + BMP_HEAD }, { 10, BMP_HEAD }, { 14, 40 }, { 18, (uint32_t)w }, { 22, (uint32_t)h },
                         { 26, 1 | 24 << 16 }, { 34, size }, { 38, 2835 }, { 42, 2835 } };
    for (int i = 0; i < BMP_HEAD; i++) out[i] = 0;
    out[0] = 'B';
    out[1] = 'M';
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++)
        for (int k = 0; k < 4; k++) out[at[i][0] + (uint32_t)k] = (uint8_t)(at[i][1] >> 8 * k);
}

#endif
