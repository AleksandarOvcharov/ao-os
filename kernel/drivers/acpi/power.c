/* Switching off and restarting the way the firmware's tables say (ACPI 6, chapters 4.8 and 7.4). */
#include "power.h"
#include "acpi.h"
#include "io.h"
#include "string.h"
#include "timer.h"
#include "vmm.h"

#define SLEEP      (1u << 13)                   /* in the control register: go to sleep now, */
#define KIND(n)    ((n) << 10)                  /* this deep */
#define NO_PORTS   (1u << 20)                   /* flags: a computer without those registers, */
#define HAS_RESET  (1u << 10)                   /* and one that says how to restart it */

static uint32_t get32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t get64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }

/* A small number in AML. Moves *at behind it; -1: it is something else. */
static int number(const uint8_t* p, uint32_t len, uint32_t* at) {
    static const uint8_t bytes[] = { 1, 2, 4 };        /* of what 0x0A, 0x0B and 0x0C begin */
    if (*at >= len) return -1;
    uint8_t op = p[(*at)++];
    if (op <= 1) return op;
    if (op < 0x0A || op > 0x0C || *at + bytes[op - 0x0A] > len) return -1;
    int value = p[*at];
    *at += bytes[op - 0x0A];
    return value;
}

int acpi_off_kinds(const uint8_t* p, uint32_t len, int kinds[2]) {
    for (uint32_t i = 36; i + 7 < len; i++) {
        if (memcmp(p + i, "_S5_", 4) != 0 || p[i + 4] != 0x12) continue;       /* a package */
        uint32_t at = i + 5;
        at += 1u + (p[at] >> 6) + 1;                    /* its length, and how many are in it */
        kinds[0] = number(p, len, &at);
        kinds[1] = number(p, len, &at);
        if (kinds[1] < 0) kinds[1] = kinds[0];
        if (kinds[0] >= 0 && kinds[0] < 8 && kinds[1] < 8) return 1;
    }
    return 0;
}

/* A register as the tables describe one: 12 bytes. Only those behind a port or in memory. */
static void write_register(const uint8_t* r, uint8_t value) {
    uint64_t at = get64(r + 4);
    if (!at) return;
    if (r[0] == 1) outb((uint16_t)at, value);
    volatile uint8_t* m = r[0] == 0 ? vmm_map_device(at, 1) : 0;
    if (m) *m = value;
}

/* shortcut: the firmware's own preparations (the method _PTS) are left out, they are a program in AML; add an
 * interpreter when a computer does not switch off without them. */
void acpi_power_off(void) {
    uint32_t len, dsdt_len;
    int kinds[2];
    const uint8_t* f = acpi_find("FACP", &len);
    const uint8_t* dsdt = acpi_find("DSDT", &dsdt_len);
    if (!f || len < 116 || !dsdt || !acpi_off_kinds(dsdt, dsdt_len, kinds)) return;
    if (get32(f + 112) & NO_PORTS) {
        if (len >= 256) write_register(f + 244, (uint8_t)(kinds[0] << 2 | 1 << 5));
        return;
    }
    uint16_t a = (uint16_t)get32(f + 64), b = (uint16_t)get32(f + 68), ask = (uint16_t)get32(f + 48);
    if (!a) return;
    if (!(inw(a) & 1) && ask && f[52]) {        /* the firmware still has these registers to itself */
        outb(ask, f[52]);
        stopwatch_t t = stopwatch_start();
        while (!(inw(a) & 1) && stopwatch_ms(&t) < 3000) io_wait();
    }
    asm volatile("wbinvd");
    outw(a, (uint16_t)((inw(a) & ~KIND(7u)) | KIND((uint32_t)kinds[0]) | SLEEP));
    if (b) outw(b, (uint16_t)((inw(b) & ~KIND(7u)) | KIND((uint32_t)kinds[1]) | SLEEP));
}

void acpi_reset(void) {
    uint32_t len;
    const uint8_t* f = acpi_find("FACP", &len);
    if (f && len >= 129 && get32(f + 112) & HAS_RESET) write_register(f + 116, f[128]);
}
