/* Host test: sound files (apps/shared/wav.h). */
#include <stdio.h>
#include <string.h>
#include "shared/wav.h"

static int checks, failed;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failed++; } } while (0)

static void put(unsigned char* p, unsigned v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> 8 * i); }

/* A head with something in front of the format and of the sound. Its length. */
static unsigned head(unsigned char* f, int channels, int rate, int bits, unsigned length) {
    memcpy(f, "RIFF\0\0\0\0WAVEodd \3\0\0\0abc\0fmt \20\0\0\0", 32);
    put(f + 32, 1, 2); put(f + 34, (unsigned)channels, 2); put(f + 36, (unsigned)rate, 4); put(f + 40, (unsigned)(rate * channels * bits / 8), 4);
    put(f + 44, (unsigned)(channels * bits / 8), 2); put(f + 46, (unsigned)bits, 2);
    memcpy(f + 48, "LIST\4\0\0\0abcddata", 16); put(f + 64, length, 4);
    return 68;
}

int main(void) {
    static unsigned char f[4096];
    static short out[12000];
    wav_t w;
    int used;
    unsigned n = head(f, 2, 44100, 16, 1000);
    CHECK(wav_open(&w, f, n) == 0 && w.rate == 44100 && w.channels == 2 && w.bytes == 2 && w.start == n && w.length == 1000 && wav_frame(&w) == 4);
    for (unsigned i = 0; i < n; i++) CHECK(wav_open(&w, f, i) == -1);           /* cut off */
    static const struct { int at, bytes; unsigned value; } wrong[] = { { 32, 2, 3 }, { 34, 2, 0 }, { 34, 2, 9 }, { 36, 4, 0 }, { 36, 4, 0x80000000u }, { 46, 2, 0 }, { 46, 2, 4 },
        { 46, 2, 12 }, { 46, 2, 64 }, { 28, 4, 8 }, { 28, 4, 0xFFFFFFFFu }, { 52, 4, 0xFFFFFFF0u }, { 24, 4, 0 }, { 0, 1, 'X' }, { 8, 1, 'X' } };
    for (unsigned i = 0; i < sizeof wrong / sizeof wrong[0]; i++) {
        head(f, 2, 44100, 16, 1000); put(f + wrong[i].at, wrong[i].value, wrong[i].bytes);
        CHECK(wav_open(&w, f, n) == -1);
    }

    /* The same rate: the numbers come out as they are, after one of silence */
    n = head(f, 2, 48000, 16, 12); wav_open(&w, f, n);
    static const short three[] = { 100, -200, 32767, -32768, 5, 6 };
    CHECK(wav_convert(&w, (const unsigned char*)three, 12, &used, out, 100) == 3 && used == 12 && out[0] == 0 && memcmp(out + 2, three, 8) == 0);
    wav_open(&w, f, n);                                                         /* one by one, and with too little */
    CHECK(wav_convert(&w, (const unsigned char*)three, 3, &used, out, 100) == 0 && used == 0);
    CHECK(wav_convert(&w, (const unsigned char*)three, 12, &used, out, 1) == 1 && wav_convert(&w, (const unsigned char*)three + used, 12 - used, &used, out, 1) == 1 && out[0] == 100 && out[1] == -200);

    /* Other sizes of the numbers */
    wav_open(&w, f, head(f, 1, 48000, 8, 3)); CHECK(wav_convert(&w, (const unsigned char*)"\x80\xFF\x00\x80", 4, &used, out, 9) == 4 && out[4] == 127 * 256 && out[5] == out[4] && out[6] == -32768);
    wav_open(&w, f, head(f, 1, 48000, 24, 6)); CHECK(wav_convert(&w, (const unsigned char*)"\x55\x34\x12\x55\xFE\xFF", 6, &used, out, 9) == 2 && out[2] == 0x1234);
    wav_open(&w, f, head(f, 2, 48000, 32, 8)); CHECK(wav_convert(&w, (const unsigned char*)"\0\0\x34\x12\0\0\xFE\xFF\0\0\0\0\0\0\0\0", 16, &used, out, 9) == 2 && out[2] == 0x1234 && out[3] == -2);

    /* A slower one becomes longer, a faster one shorter, in a straight line between the numbers */
    static short ramp[800];
    for (int i = 0; i < 800; i++) ramp[i] = (short)(i * 60 - 24000);
    static const int rates[] = { 8000, 11025, 44100, 48000, 96000 };
    for (int r = 0; r < 5; r++) {
        wav_open(&w, f, head(f, 1, rates[r], 16, 1600));
        int made = 0, at = 0, straight = 1, first = 48000 / rates[r] + 2;
        for (int piece = 0; at < 1600 && piece < 5000; piece++) {               /* in pieces that end within numbers */
            made += wav_convert(&w, (const unsigned char*)ramp + at, 1600 - at < 7 ? 1600 - at : 7, &used, out + made * 2, 6000 - made);
            at += used;
        }
        int wanted = (int)(800LL * 48000 / rates[r]);
        CHECK(at == 1600 && made >= wanted - 1 && made <= wanted + 1);
        double step = 60.0 * rates[r] / 48000;
        for (int i = first; i < made; i++) { double d = out[i * 2] - out[i * 2 - 2] - step; straight &= d > -1.1 && d < 1.1; }
        CHECK(straight);
    }
    wav_open(&w, f, head(f, 1, 1000, 16, 4)); memcpy(ramp, "\xFF\x7F\0\x80", 4);      /* as far apart as there is */
    CHECK(wav_convert(&w, (const unsigned char*)ramp, 4, &used, out, 200) == 96 && out[96] == 32767 && out[2 * 72] < 40 && out[2 * 72] > -40 && out[190] < -30000);

    if (failed) return 1;
    printf("PASS wav (%d checks)\n", checks);
    return 0;
}
