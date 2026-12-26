/* Collecting unpredictability. Two ways in: the moments at which interrupts and
 * device operations happen, and a jitter collector that times memory accesses
 * and hashing, whose duration depends on caches, pipelines and interrupts. */
#include "entropy.h"
#include "crypto.h"
#include "rtc.h"
#include "spinlock.h"
#include "string.h"

#define SAMPLES_NEEDED  2048      /* usable ones: well over 256 bits */
#define SAMPLES_LIMIT   65536

static uint64_t pool[8];
static uint32_t events;
static spinlock_t lock = SPINLOCK(LOCK_ENTROPY);

void entropy_event(uint32_t source) {
    uint64_t flags = spin_lock(&lock);
    uint32_t i = events++ & 7;
    pool[i] = ((pool[i] << 19) | (pool[i] >> 45)) ^ arch_cycles()
              ^ ((uint64_t)source << 56) ^ pool[(i + 3) & 7];
    spin_unlock(&lock, flags);
}

uint32_t entropy_events(void) { return events; }

void entropy_snapshot(uint8_t out[32]) {
    uint64_t copy[9];
    uint64_t flags = spin_lock(&lock);
    memcpy(copy, pool, sizeof(pool));
    spin_unlock(&lock, flags);
    copy[8] = arch_cycles();
    hash(HASH_SHA256, copy, sizeof(copy), out);
}

int entropy_collect(uint8_t out[32]) {
    static uint8_t memory[8192];
    sha256_t s;
    sha256_init(&s);

    /* A sample counts only if the time it took differs from the last one, and
     * so does the size of that change: a stopped or perfectly regular clock
     * earns nothing. */
    uint32_t usable = 0, where = 0;
    uint64_t last = 0, last_change = 0;
    for (uint32_t i = 0; i < SAMPLES_LIMIT && usable < SAMPLES_NEEDED; i++) {
        uint64_t start = arch_cycles();
        for (int step = 0; step < 32; step++) {
            where = (where * 1103515245u + 12345u + (uint32_t)last) % sizeof(memory);
            memory[where] = (uint8_t)(memory[where] + step + 1);
        }
        sha256_update(&s, &memory[where], 1);
        sha256_update(&s, &start, sizeof(start));
        uint64_t took = arch_cycles() - start;
        uint64_t change = took - last;
        if (took != last && change != last_change) usable++;
        last = took;
        last_change = change;
        sha256_update(&s, &took, sizeof(took));
        if (i % 16 == 0) {
            uint32_t pit = arch_pit_count();
            sha256_update(&s, &pit, sizeof(pit));
        }
    }

    int hardware = 0;
    for (int i = 0; i < 4; i++) {
        uint64_t value;
        if (!arch_hw_random(&value)) break;
        sha256_update(&s, &value, sizeof(value));
        hardware++;
    }

    uint8_t recorded[32];
    entropy_snapshot(recorded);
    sha256_update(&s, recorded, sizeof(recorded));
    rtc_time_t now;
    memset(&now, 0, sizeof(now));
    rtc_read(&now);                          /* no secret, but differs per boot */
    sha256_update(&s, &now, sizeof(now));
    sha256_final(&s, out);

    return usable >= SAMPLES_NEEDED || hardware == 4 ? 0 : -1;
}
