/* Interrupts that a device sends as a message: it writes a vector to the address of a processor's own controller (MSI, MSI-X).
 * No wire, so nothing is shared and the PIC has no part in it. An IOMMU lets such writes through as they are, as long as
 * it was not told to remap interrupts, and vtd.c switches that off.
 * shortcut: all go to the first processor; spread them when that one has too much to do. */
#include "pci.h"
#include "apic.h"
#include "idt.h"
#include "io.h"
#include "smp.h"

#define COMMAND    0x04
#define NO_WIRE    (1u << 10)
#define MSI        0x05                         /* capabilities */
#define MSI_X      0x11
#define TO         0xFEE00000u                  /* a processor's controller, its number from bit 12 on */

extern const uint64_t device_handlers[DEVICE_VECTORS + 1];          /* boot/interrupt/device.asm */
static void (*wanted[DEVICE_VECTORS + 1])(void);
uint32_t device_interrupts;                     /* how many came; the tests look at it */

static uint32_t rd(const pci_device_t* dev, int at) { return pci_config_read32(dev->bus, dev->slot, dev->function, (uint8_t)at); }

static int msi_x_on(const pci_device_t* dev, int at, uint32_t to, uint32_t vector) {
    uint32_t control = rd(dev, at), where = rd(dev, at + 4);
    volatile uint32_t* entry = (volatile uint32_t*)pci_memory(dev, where & 7, where & ~7u, 16);        /* the first: a driver has one */
    if (!entry) return -1;
    pci_config_write32(dev, (uint8_t)at, control | 3u << 30);           /* on, and all of them held back */
    entry[0] = to;
    entry[1] = 0;
    entry[2] = vector;
    entry[3] = 0;
    pci_config_write32(dev, (uint8_t)at, (control | 1u << 31) & ~(1u << 30));
    return 0;
}

static int msi_on(const pci_device_t* dev, int at, uint32_t to, uint32_t vector) {
    uint32_t control = rd(dev, at);
    int data = at + (control & 1u << 23 ? 12 : 8);                      /* it knows addresses of 64 bits */
    pci_config_write32(dev, (uint8_t)(at + 4), to);
    if (data == at + 12) pci_config_write32(dev, (uint8_t)(at + 8), 0);
    pci_config_write32(dev, (uint8_t)data, (rd(dev, data) & 0xFFFF0000) | vector);
    if (control & 1u << 24) pci_config_write32(dev, (uint8_t)(data + 4), 0);      /* none held back */
    pci_config_write32(dev, (uint8_t)at, (control & ~(7u << 20)) | 1u << 16);     /* one vector, on */
    return 0;
}

int pci_interrupt(const pci_device_t* dev, void (*handler)(void)) {
    int n = 0, msi_x = pci_capability(dev, MSI_X), msi = pci_capability(dev, MSI);
    while (n < DEVICE_VECTORS && wanted[n] && wanted[n] != handler) n++;
    if (n == DEVICE_VECTORS || (!msi_x && !msi) || apic_enable() != 0) return -1;
    wanted[n] = handler;
    idt_set_gate((uint8_t)(VECTOR_DEVICE + n), device_handlers[n], 0x08, 0x8E);
    uint32_t to = TO | apic_id() << 12, vector = (uint32_t)(VECTOR_DEVICE + n);
    if ((!msi_x || msi_x_on(dev, msi_x, to, vector) != 0) && (!msi || msi_on(dev, msi, to, vector) != 0)) return -1;
    pci_config_write32(dev, COMMAND, (rd(dev, COMMAND) & 0xFFFF) | NO_WIRE);
    return 0;
}

void pci_interrupted(uint64_t n) {
    device_interrupts++;
    wanted[n]();
    if (n < DEVICE_VECTORS) { apic_done(); return; }
    outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

void irq14_interrupt(void (*handler)(void)) {
    wanted[DEVICE_VECTORS] = handler;
    idt_set_gate(46, device_handlers[DEVICE_VECTORS], 0x08, 0x8E);
    idt_unmask_irq(14);
}
