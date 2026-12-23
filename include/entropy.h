#ifndef ENTROPY_H
#define ENTROPY_H

/* Where the random numbers come from: the CPU-specific sources
 * (kernel/arch/x86_64/entropy.c) and their collection (kernel/crypto/entropy.c).
 * Users want random_bytes() from crypto.h. */

#include <stdint.h>

/* ── Sources ──────────────────────────────────────────────────────────── */
uint64_t arch_cycles(void);                 /* timestamp counter */
uint32_t arch_pit_count(void);              /* the PIT's own oscillator, or that of what replaces it */
int      arch_hw_random(uint64_t* out);     /* RDSEED / RDRAND; 1 if it gave a value */
uint64_t arch_irq_save(void);
void     arch_irq_restore(uint64_t flags);

/* ── Collection ───────────────────────────────────────────────────────── */
enum { ENTROPY_TIMER = 1, ENTROPY_KEYBOARD, ENTROPY_NETWORK, ENTROPY_DISK };

/* Called from interrupt handlers and drivers: records when something happened.
 * A few instructions only. */
void entropy_event(uint32_t source);
/* Number of events so far, and a digest of everything they recorded. */
uint32_t entropy_events(void);
void entropy_snapshot(uint8_t out[32]);
/* A full-strength seed from timing jitter and the hardware generator. 0, or -1
 * if neither source behaves like a source of randomness. */
int entropy_collect(uint8_t out[32]);

#endif
