/* Host test: the pictures paint.aob opens and saves (apps/window/paint/bmp.h). */
#include <stdio.h>
#include <string.h>
#include "window/paint/bmp.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static void number(uint8_t* p, uint32_t v) { for (int k = 0; k < 4; k++) p[k] = (uint8_t)(v >> 8 * k); }

int main(void) {
    static bmp_t b;
    uint8_t f[BMP_START] = { 0 }, out[64];
    bmp_write_head(f, 5, 3);
    CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) == 0 && b.w == 5 && b.h == 3 && b.bits == 24 && b.row == 16 && b.data == 54 && !b.from_top);
    CHECK(bmp_number(f + 2) == 54 + 48);
    CHECK(bmp_read(&b, f, BMP_HEAD - 1, 100, 100) != 0 && bmp_read(&b, f, BMP_HEAD, 4, 100) != 0 && bmp_read(&b, f, BMP_HEAD, 100, 2) != 0);
    number(f + 22, (uint32_t)-3);
    CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) == 0 && b.h == 3 && b.from_top);
    number(f + 22, 0x80000000u); CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) != 0);
    number(f + 22, 3); number(f + 18, 0); CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) != 0);
    number(f + 18, 5); number(f + 30, 1); CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) != 0);     /* compressed */
    number(f + 30, 0); f[0] = 'X'; CHECK(bmp_read(&b, f, BMP_HEAD, 100, 100) != 0); f[0] = 'B';

    for (int bits = 1; bits <= 8; bits *= 2) {              /* with a palette: color i is (i, 2i, 3i) */
        if (bits == 2) continue;
        f[28] = (uint8_t)bits; number(f + 46, 0); number(f + 10, 54 + (4u << bits));
        for (int i = 0; i < 256; i++) { f[54 + i * 4] = (uint8_t)i; f[55 + i * 4] = (uint8_t)(2 * i); f[56 + i * 4] = (uint8_t)(3 * i); }
        CHECK(bmp_read(&b, f, BMP_START, 100, 100) == 0 && b.row == (bits == 8 ? 8 : 4));
        bmp_unpack(&b, (const uint8_t*)(bits == 1 ? "\x50" : bits == 4 ? "\x01\x0F\x20" : "\0\1\xFF\2\3"), out);
        CHECK(out[0] == 0 && out[3] == 1 && out[4] == 2 && out[5] == 3 && out[6] == (bits == 8 ? 255 : 0) && out[9] == (bits == 1 ? 1 : bits == 4 ? 15 : 2));
    }
    f[28] = 8; number(f + 46, 0xFFFFFFFFu); CHECK(bmp_read(&b, f, 60, 100, 100) == 0 && b.palette[1][0] == 0);     /* the palette is cut off */
    number(f + 14, 0xFFFFFFF0u); CHECK(bmp_read(&b, f, BMP_START, 100, 100) != 0); number(f + 14, 40);
    f[28] = 32; CHECK(bmp_read(&b, f, BMP_START, 100, 100) == 0 && b.row == 20);
    bmp_unpack(&b, (const uint8_t*)"abc-def-ghi-jkl-mno-", out); CHECK(memcmp(out, "abcdefghijklmno", 15) == 0);
    f[28] = 16; CHECK(bmp_read(&b, f, BMP_START, 100, 100) != 0);
    if (failed) return 1;
    printf("PASS pictures (%d checks)\n", checks);
    return 0;
}
