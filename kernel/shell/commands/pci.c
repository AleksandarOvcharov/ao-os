/* lspci: the devices on PCI, and who drives them. */
#include "commands_internal.h"
#include "pci.h"

static const struct { uint16_t kind; const char* name; } kinds[] = {    /* class and subclass; with 0xFF: all others of the class */
    { 0x0101, "IDE disks" }, { 0x0106, "SATA disks" }, { 0x0108, "NVMe drive" }, { 0x01FF, "Storage" },
    { 0x0200, "Ethernet" }, { 0x0280, "Network" }, { 0x02FF, "Network" }, { 0x03FF, "Graphics" },
    { 0x0403, "Sound" }, { 0x04FF, "Multimedia" }, { 0x05FF, "Memory" }, { 0x0600, "Processor's bridge" }, { 0x0601, "ISA bridge" },
    { 0x0604, "PCI bridge" }, { 0x06FF, "Bridge" }, { 0x07FF, "Serial port" }, { 0x0805, "SD or eMMC" }, { 0x08FF, "System" },
    { 0x09FF, "Input" }, { 0x0C03, "USB" }, { 0x0C05, "SMBus" }, { 0x0CFF, "Serial bus" }, { 0x0DFF, "Wireless" },
};

static void byte(uint8_t n) {
    static const char digits[] = "0123456789abcdef";
    terminal_putchar(digits[n >> 4]);
    terminal_putchar(digits[n & 15]);
}

static void column(const char* text, size_t width) {
    terminal_writestring(text);
    for (size_t n = strlen(text); n < width; n++) terminal_putchar(' ');
}

void cmd_lspci(void) {
    pci_device_t* d;
    for (int n = pci_get_devices(&d); n > 0; n--, d++) {
        const char* name = "Other";
        for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) {
            if (kinds[i].kind >> 8 != d->class_code || ((kinds[i].kind & 0xFF) != 0xFF && (kinds[i].kind & 0xFF) != d->subclass)) continue;
            name = kinds[i].name;
            break;
        }
        byte(d->bus); terminal_putchar(':'); byte(d->slot); terminal_putchar('.'); terminal_putchar((char)('0' + d->function));
        terminal_putchar(' ');
        byte((uint8_t)(d->vendor_id >> 8)); byte((uint8_t)d->vendor_id); terminal_putchar(':');
        byte((uint8_t)(d->device_id >> 8)); byte((uint8_t)d->device_id);
        terminal_putchar(' ');
        column(name, 20);
        terminal_writestring(d->driver ? d->driver : "-");
        terminal_putchar('\n');
    }
}
