/* The random number generator: a ChaCha20 generator seeded from
 * kernel/crypto/entropy.c, with "fast key erasure" - every request replaces the
 * key, so a later look at memory does not reveal earlier output. */
#include "crypto.h"
#include "entropy.h"
#include "spinlock.h"
#include "string.h"

static uint8_t key[32];
static int seeded;
static uint32_t mixed_events;
static spinlock_t lock = SPINLOCK(LOCK_RANDOM);        /* for all three */

/* key = HMAC(key, material). With the lock. */
static void mix(const uint8_t material[32]) {
    uint8_t next[32];
    hmac_sha256(key, sizeof(key), material, 32, next);
    memcpy(key, next, sizeof(key));
}

int random_init(void) {
    uint8_t seed[32];
    if (entropy_collect(seed) != 0) return -1;
    uint64_t flags = spin_lock(&lock);
    mix(seed);
    seeded = 1;
    spin_unlock(&lock, flags);
    memset(seed, 0, sizeof(seed));
    return 0;
}

int random_bytes(void* out, size_t len) {
    static const uint8_t nonce[12];
    memset(out, 0, len);
    if (!seeded && random_init() != 0) return -1;

    uint64_t flags = spin_lock(&lock);
    if (entropy_events() != mixed_events) {      /* stir in what happened since */
        uint8_t recent[32];
        mixed_events = entropy_events();
        entropy_snapshot(recent);
        mix(recent);
    }

    /* 64 bytes of stream: the next key, and a key for this request only. */
    uint8_t block[64];
    memset(block, 0, sizeof(block));
    chacha20_xor(key, nonce, 0, block, sizeof(block));
    memcpy(key, block, 32);
    spin_unlock(&lock, flags);

    chacha20_xor(block + 32, nonce, 0, out, len);
    memset(block, 0, sizeof(block));
    return 0;
}
