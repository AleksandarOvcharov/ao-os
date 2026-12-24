/* Looks for a battery (device PNP0C0A) in the firmware's ACPI tables */
#include "battery.h"
#include "acpi.h"
#include "string.h"

static int names_battery(const uint8_t* p, uint32_t len) {
    static const uint8_t number[] = { 0x0C, 0x41, 0xD0, 0x0C, 0x0A };     /* PNP0C0A as a number in AML */
    for (uint32_t i = 36; i + sizeof number <= len; i++)
        if (memcmp(p + i, number, sizeof number) == 0 || (i + 7 <= len && memcmp(p + i, "PNP0C0A", 7) == 0)) return 1;
    return 0;
}

int battery_present(void) {
    static int found = -1;                      /* the tables do not change, and a device mapping is never given back */
    if (found >= 0) return found;
    uint32_t len;
    const uint8_t* p = acpi_find("DSDT", &len);
    found = p && names_battery(p, len);
    for (int i = 0; !found && (p = acpi_find_nth("SSDT", i, &len)); i++) found = names_battery(p, len);
    return found;
}
