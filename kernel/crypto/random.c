/* Random bytes for TLS keys: a SHA-256 pool fed with RDRAND where the CPU has
 * it, and always with the timestamp counter, its jitter and the timer. On a
 * machine without RDRAND this is only as good as that jitter - adequate for a
 * hobby system, not for secrets that matter. */
#include "crypto.h"
#include "timer.h"
#include "string.h"

static uint8_t pool[32];
static uint64_t counter;

static uint64_t tsc(void) {
    uint32_t lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static int has_rdrand(void) {
    uint32_t a = 1, b, c = 0, d;
    asm volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (c >> 30) & 1;
}

static void stir(void) {
    sha256_t s;
    sha256_init(&s);
    sha256_update(&s, pool, sizeof(pool));
    int hw = has_rdrand();
    for (int i = 0; i < 64; i++) {
        uint64_t sample[3] = { tsc(), timer_get_ticks(), 0 };
        if (hw) {
            uint8_t ok;
            asm volatile("rdrand %0; setc %1" : "=r"(sample[2]), "=qm"(ok));
            if (!ok) sample[2] = tsc();
        }
        sha256_update(&s, sample, sizeof(sample));
        for (volatile int spin = 0; spin < (int)(sample[0] & 63); spin++) { }
    }
    sha256_final(&s, pool);
}

void random_bytes(void* out, size_t len) {
    uint8_t* p = (uint8_t*)out;
    stir();
    while (len) {
        uint8_t block[32];
        sha256_t s;
        sha256_init(&s);
        sha256_update(&s, pool, sizeof(pool));
        counter++;
        sha256_update(&s, &counter, sizeof(counter));
        sha256_final(&s, block);
        size_t n = len < 32 ? len : 32;
        memcpy(p, block, n);
        p += n;
        len -= n;
    }
}
