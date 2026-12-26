/* Gives the devices on PCI to the drivers. */
#include "pci.h"
#include "timer.h"
#include "vmm.h"

#define COMMAND     0x04
#define MASTER      4u

uint8_t pci_capability(const pci_device_t* dev, uint8_t id) {
    if (!(pci_config_read32(dev->bus, dev->slot, dev->function, COMMAND) & 1u << 20)) return 0;
    uint8_t at = (uint8_t)pci_config_read32(dev->bus, dev->slot, dev->function, 0x34) & 0xFC;
    for (int i = 0; at && i < 48; i++) {
        uint32_t cap = pci_config_read32(dev->bus, dev->slot, dev->function, at);
        if ((cap & 0xFF) == id) return at;
        at = (cap >> 8) & 0xFC;
    }
    return 0;
}

static void power_on(const pci_device_t* dev) {
    uint8_t at = pci_capability(dev, 1);
    uint32_t state = at ? pci_config_read32(dev->bus, dev->slot, dev->function, (uint8_t)(at + 4)) : 0;
    if (!(state & 3)) return;
    pci_config_write32(dev, (uint8_t)(at + 4), state & ~(3u | 1u << 15));
    timer_wait(2);
    for (int b = 0; b < 6; b++) pci_config_write32(dev, (uint8_t)(0x10 + b * 4), dev->bar[b]);     /* some forget them */
}

static void set_master(const pci_device_t* dev, int on) {
    uint32_t cmd = pci_config_read32(dev->bus, dev->slot, dev->function, COMMAND);
    /* Upper half is the write-one-to-clear status register: write zeros. */
    pci_config_write32(dev, COMMAND, (cmd & 0xFFFFu & ~MASTER) | 3u | (on ? MASTER : 0));
}

int pci_start(const pci_driver_t* driver) {
    pci_device_t* devices;
    int n = pci_get_devices(&devices), taken = 0;
    for (int i = 0; i < n; i++) {
        pci_device_t* dev = &devices[i];
        uint32_t kind = (uint32_t)dev->class_code << 16 | (uint32_t)dev->subclass << 8 | dev->prog_if;
        if (dev->driver || (kind & driver->mask) != driver->kind) continue;
        power_on(dev);
        set_master(dev, 1);
        if (driver->start(dev) == 0) { dev->driver = driver->name; taken++; }
        else set_master(dev, 0);
    }
    return taken;
}

volatile uint8_t* pci_memory(const pci_device_t* dev, int bar, uint32_t at, uint32_t bytes) {
    if (bar > 5) return 0;
    uint64_t phys = dev->bar[bar] & ~0xFull;
    if ((dev->bar[bar] & 6) == 4 && bar < 5) phys |= (uint64_t)dev->bar[bar + 1] << 32;
    return phys && !(dev->bar[bar] & 1) ? vmm_map_device(phys + at, bytes) : 0;
}

volatile uint8_t* pci_registers(const pci_device_t* dev, uint32_t bytes) { return pci_memory(dev, 0, 0, bytes); }
