/* Finds the tables in which the firmware describes the computer. */
#include "acpi.h"
#include "bootinfo.h"
#include "string.h"
#include "vmm.h"

#define TABLE_MAX (1u << 20)

static uint32_t get32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t get64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }

static int sums_to_zero(const uint8_t* p, uint32_t n) {
    uint8_t sum = 0;
    while (n--) sum += *p++;
    return sum == 0;
}

static int is_root(const uint8_t* p) { return memcmp(p, "RSD PTR ", 8) == 0 && sums_to_zero(p, 20); }

/* The UEFI loader says where it is; on a BIOS it is in one of two places. */
static const uint8_t* find_root(void) {
    uint64_t given = *BOOT_ACPI;
    if (given) {
        const uint8_t* p = vmm_map_device(given, 36);
        return p && is_root(p) ? p : 0;
    }
    uintptr_t extended = 0x40E;
    asm("" : "+r"(extended));               /* the compiler takes a small constant for a null pointer */
    extended = (uintptr_t)*(const volatile uint16_t*)extended << 4;
    if (extended >= 0x80000 && extended < 0xA0000)
        for (uintptr_t at = extended; at < extended + 1024; at += 16) if (is_root((const uint8_t*)at)) return (const uint8_t*)at;
    for (uintptr_t at = 0xE0000; at < 0x100000; at += 16) if (is_root((const uint8_t*)at)) return (const uint8_t*)at;
    return 0;
}

static const uint8_t* table(uint64_t phys, const char* name, uint32_t* length) {
    const uint8_t* head = phys ? vmm_map_device(phys, 36) : 0;
    if (!head || memcmp(head, name, 4) != 0) return 0;
    *length = get32(head + 4);
    if (*length < 36 || *length > TABLE_MAX) return 0;
    const uint8_t* whole = vmm_map_device(phys, *length);
    return whole && sums_to_zero(whole, *length) ? whole : 0;
}

const uint8_t* acpi_find(const char* name, uint32_t* length) { return acpi_find_nth(name, 0, length); }

const uint8_t* acpi_find_nth(const char* name, int nth, uint32_t* length) {
    if (memcmp(name, "DSDT", 4) == 0) {         /* not in the list: "FACP" says where it is */
        const uint8_t* facp = nth ? 0 : acpi_find("FACP", length);
        if (!facp || *length < 44) return 0;
        uint64_t at = *length >= 148 ? get64(facp + 140) : 0;
        return table(at ? at : get32(facp + 40), name, length);
    }
    const uint8_t* root = find_root();
    if (!root) return 0;
    uint32_t size, each = 8;
    const uint8_t* list = root[15] >= 2 ? table(get64(root + 24), "XSDT", &size) : 0;
    if (!list) { list = table(get32(root + 16), "RSDT", &size); each = 4; }
    if (!list) return 0;
    for (uint32_t at = 36; at + each <= size; at += each) {
        const uint8_t* found = table(each == 8 ? get64(list + at) : get32(list + at), name, length);
        if (found && nth-- == 0) return found;
    }
    return 0;
}
