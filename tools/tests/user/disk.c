/* disk.aob [KB]: writes a file, reads it again, and tells how fast that was, which part of the time another thread
 * could compute meanwhile, and how long it stood still at most. Then two threads use a file each. */
#include "ao.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"

#define PIECE 65536u
#define NAME  "disk.tmp"

static char data[PIECE], got[PIECE];
static volatile int over;
static volatile uint64_t mine, longest;
static uint64_t ms;

static uint64_t cycles(void) { uint32_t a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return (uint64_t)d << 32 | a; }

static int compute(void* unused) {
    (void)unused;
    for (uint64_t before = cycles(); !over; ) {
        uint64_t now = cycles();
        if (now - before > longest) longest = now - before;
        if (now - before < ms / 20) mine += now - before;       /* longer: somebody else had the processor */
        before = now;
    }
    return 0;
}

static void fill(uint32_t piece) {
    uint32_t x = piece * 2654435761u + 1;
    for (uint32_t i = 0; i < PIECE; i += 4) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *(uint32_t*)(void*)(data + i) = x; }
}

/* Its own file, piece by piece: many commands that could get mixed with another thread's. */
static int use(void* name) {
    char out[1024], in[1024];
    int bad = 0;
    for (int round = 0; round < 3; round++) {
        int fd = ao_open_mode(name, AO_O_WRITE);
        for (int i = 0; i < 24; i++) { memset(out, *(char*)name + round + i, sizeof out); bad += ao_fwrite(fd, out, sizeof out) != (int)sizeof out; }
        ao_close(fd);
        fd = ao_open(name);
        for (int i = 0; i < 24; i++) { memset(out, *(char*)name + round + i, sizeof out); bad += ao_read(fd, in, sizeof in) != (int)sizeof in || memcmp(in, out, sizeof in) != 0; }
        ao_close(fd);
    }
    ao_unlink(name);
    return bad;
}

int main(void) {
    uint32_t pieces = (ao_argc() > 1 ? (uint32_t)atoi(ao_argv(1)) : 4096) * 1024 / PIECE;
    int failures = 0;
    int start = ao_uptime();
    uint64_t c = cycles();
    ao_sleep_ticks(50);
    ms = (cycles() - c) / ((uint64_t)(ao_uptime() - start) * 10);
    for (int busy = 0; busy < 2; busy++)
        for (int reading = 0; reading < 2; reading++) {
            int thread = 0;
            over = 0; mine = longest = 0;
            c = cycles();
            if (busy) thread = ao_thread_start(compute, 0);
            int fd = ao_open_mode(NAME, reading ? AO_O_READ : AO_O_WRITE);
            uint32_t all = reading && pieces < 64 ? 8 * pieces : pieces;     /* so few are over too soon to measure */
            for (uint32_t i = 0; i < all; i++) {
                if (i % pieces == 0) ao_seek(fd, 0, 0);
                fill(i % pieces);
                int n = reading ? ao_read(fd, got, PIECE) : ao_fwrite(fd, data, PIECE);
                if (n == (int)PIECE && (!reading || memcmp(got, data, PIECE) == 0)) continue;
                if (!failures++) printf("%s piece %u of %s: %d\n", busy ? "busy," : "alone,", (unsigned)i, reading ? "read" : "write", n);
            }
            uint64_t took = (cycles() - c) / ms;
            ao_close(fd);
            uint64_t part = mine / ms * 100 / (took + !took);
            over = 1;
            if (busy) ao_thread_join(thread, 0);
            printf("%s%s: %u KB/s", reading ? "read" : "write", busy ? " busy" : "", (unsigned)((uint64_t)all * (PIECE / 1024) * 1000 / (took + !took)));
            if (busy) printf(", others had %u%%, stood still %u ms", (unsigned)part, (unsigned)(longest / ms));
            printf("\n");
        }
    ao_unlink(NAME);
    static char one[] = "one.tmp", two[] = "two.tmp";
    if (pieces >= 64) {                         /* not when the disk was made slow */
        int thread = ao_thread_start(use, two), bad = 1;
        int mine_bad = use(one);
        if (mine_bad) printf("first thread: %d\n", mine_bad);
        failures += mine_bad;
        ao_thread_join(thread, &bad);
        failures += bad;
        if (bad) printf("two threads: %d\n", bad);
    }
    printf("disk done, failures: %d\n", failures);
    return failures != 0;
}
