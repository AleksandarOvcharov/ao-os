/* Looks for a battery (device PNP0C0A) in the firmware's ACPI tables */
#include "battery.h"
#include <stdint.h>
#include "string.h"

#define MAPPED 0x80000000u              /* the bootloader maps the first 2 GiB */

static uint32_t u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

static int sums_to_zero(const uint8_t* p, uint32_t len) {
    uint8_t sum = 0;
    for (uint32_t i = 0; i < len; i++) sum = (uint8_t)(sum + p[i]);
    return sum == 0;
}

/* The table at this address with its length, or 0 if it is not a good one. */
static const uint8_t* table(uint32_t at, uint32_t* len) {
    if (at < 0x400 || at >= MAPPED - 36) return 0;
    const uint8_t* p = (const uint8_t*)(uintptr_t)at;
    *len = u32(p + 4);
    return *len >= 36 && *len <= 0x400000 && *len <= MAPPED - at && sums_to_zero(p, *len) ? p : 0;
}

static int names_battery(uint32_t at) {
    static const uint8_t number[] = { 0x0C, 0x41, 0xD0, 0x0C, 0x0A };     /* PNP0C0A as a number in AML */
    uint32_t len;
    const uint8_t* p = table(at, &len);
    for (uint32_t i = 36; p && i + sizeof number <= len; i++)
        if (memcmp(p + i, number, sizeof number) == 0 || (i + 7 <= len && memcmp(p + i, "PNP0C0A", 7) == 0)) return 1;
    return 0;
}

static const uint8_t* find_root(uint32_t from, uint32_t to) {
    for (uint32_t at = from; at < to; at += 16) {
        const uint8_t* p = (const uint8_t*)(uintptr_t)at;
        if (memcmp(p, "RSD PTR ", 8) == 0 && sums_to_zero(p, 20)) return p;
    }
    return 0;
}

int battery_present(void) {
    volatile uintptr_t where = 0x40E;           /* volatile: gcc takes a fixed low address for a mistake */
    uint32_t len, more, bios_data = (uint32_t)*(const uint16_t*)where << 4;
    const uint8_t* root = bios_data >= 0x80000 && bios_data < 0xA0000 ? find_root(bios_data, bios_data + 1024) : 0;
    if (!root) root = find_root(0xE0000, 0x100000);
    const uint8_t* list = root ? table(u32(root + 16), &len) : 0;
    if (!list) return 0;
    for (uint32_t i = 36; i + 4 <= len; i += 4) {
        const uint8_t* t = table(u32(list + i), &more);
        if (!t) continue;
        if (memcmp(t, "SSDT", 4) == 0 && names_battery(u32(list + i))) return 1;
        if (memcmp(t, "FACP", 4) == 0 && more >= 44 && names_battery(u32(t + 40))) return 1;     /* the DSDT */
    }
    return 0;
}
